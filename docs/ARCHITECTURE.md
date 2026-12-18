# Architecture

```
Browser (HTML/CSS/JS)
   │  WebSocket (runs over TCP)         ── JSON text messages
   ▼
WebSocketServer  (network/)   one thread per client, ONE mutex around the game
   ▼  text in / list of messages out
GameManager      (game/)      clients (ClientLinkedList), matchmaking (IntQueue), leaderboard (MaxHeap), rooms
   ▼
GameRoom         (game/)      players (PlayerLinkedList), turns (TurnQueue), history (MoveHistoryStack)
   ▼
LudoLogic        (game/)      rules; owns BoardArray (2D array) + Graph (BFS move validation)
```

**Separation of concerns.** `WebSocketServer` knows sockets but nothing about Ludo. `GameManager/GameRoom/LudoLogic`
know Ludo but nothing about sockets: `GameManager::onMessage(connId, text)` returns `vector<Outgoing>` (who should
receive which text). That is why the game can be tested without a network (`TestGameManager`).

## Message flow (Roll Dice)
1. Browser: `{"type":"ROLL_DICE"}` (roomCode/playerId may be included; they are verified, never trusted).
2. Server thread locks `gameManagerMutex`, `GameManager` finds the client → room → `GameRoom::rollDice`.
3. Checks: player in room? game running? their turn? no pending move? Then `LudoLogic::rollDice()` (1–6).
4. Room decides: 3rd six → lose turn; no legal move → pass turn; else wait for `MOVE_TOKEN`.
5. Server sends `DICE_RESULT` then `GAME_STATE` to every connected player of the room.

## One board, no conflicts
`BoardArray` (server) holds `int cells[15][15]` with codes (track, safe, start, home path, yard, centre). It is sent
once in `CONNECTED`; `board.js` draws exactly that grid. Tokens are sent as `{progress,row,col}` — the server computes
`row/col`, so the browser never converts positions itself.

## Message protocol
Client→server: `CREATE_ROOM, CREATE_AI_ROOM, JOIN_ROOM, LEAVE_ROOM, PLAYER_READY, START_GAME, ROLL_DICE, MOVE_TOKEN, PLAY_AGAIN,
JOIN_QUEUE, LEAVE_QUEUE, GET_LEADERBOARD, PING, GET_NAME_SUGGESTIONS`.
Server→client: `CONNECTED, ROOM_JOINED, LEFT_ROOM, PLAYER_JOINED, PLAYER_LEFT, GAME_STATE, DICE_RESULT, GAME_OVER,
LEADERBOARD, QUEUE_STATUS, PONG, NAME_SUGGESTIONS, ERROR`.

`GAME_STATE` contains: roomCode, status (LOBBY/PLAYING/FINISHED), hostId, players[tokens…], currentPlayer, dice,
awaitingMove, legalTokens, history (newest first), winner, message.

## Concurrency
Each client has its own thread (reads frames). All changes to game data happen inside
`std::lock_guard<std::mutex> gameLock(gameManagerMutex)`, so two players can never modify state simultaneously. A second
lock, `connectedClientsMutex`, guards the list of connected clients and every socket send, so frames from different threads never interleave.

## Future internet deployment
Run the same server on a public machine and open the port; for HTTPS sites put a TLS reverse proxy (nginx/Caddy) in
front (browsers need `wss://`). `socket.js` already picks `wss://` when the page is HTTPS.

## Play with AI (native C++ opponent)
`CREATE_AI_ROOM {name, aiCount: 1..3}` creates a normal `GameRoom` with the human as host and 1–3 computer players
(`Player::isAI = true`, ids like `AI103`, names "Ludo AI", "Ludo AI 2", ...). The AI players have no network
connection (`connId = -1`), are always ready and the game starts at once. Everything else (dice, rules, captures,
turn queue, history, win detection) is the **same code as for human players**.

**Who makes the AI act?** `WebSocketServer::runAiTimerLoop()` runs in its own helper thread and calls
`GameManager::onTick(nowMs)` about every 100 ms, holding the same `gameManagerMutex` as every client message.
`onTick` looks at every room that contains an AI:
1. Is the current player an AI? (`GameRoom::currentIsAI()`: the game must be PLAYING.) If not, the room's AI timer is cleared and nothing happens.
2. First time we see the AI's turn: start a "thinking" timer (`now + AI_DELAY_MS`, 900 ms) and stop. The browser shows "Ludo AI is thinking..." (`aiThinking` in `GAME_STATE`).
3. When the timer is over, do exactly **one step** and clear the timer:
   * no roll pending → `GameRoom::rollDice()` (the normal server dice) and broadcast `DICE_RESULT` + `GAME_STATE`. If the AI has no legal move the room passes the turn by itself, exactly as for humans.
   * a roll is pending → `AIPlayer::chooseToken(...)` picks a token and `GameRoom::moveToken()` plays it (the server re-validates it like a human move). Then `GAME_STATE` is broadcast, and `GAME_OVER` if the AI won.
4. An extra turn (6, capture, token home) keeps the AI as current player, so the next tick schedules its next step.

No `sleep()` is used on the game path; the timer is only a number compared with the clock, so other rooms and clients are never blocked. Because every decision is taken from the *current* room state (and the timer is cleared after each step, at game start and at game reset), an AI action can never run twice or after the match ended. `onTick` takes the time as a parameter, so the tests drive it with a fake clock.

**How the AI chooses (`game/AIPlayer.cpp`).** It asks the rule engine for the legal tokens (`LudoLogic::legalTokens`, which uses the BFS graph check), gives each legal move a score and takes the highest (the lowest token number wins ties, so it is deterministic):

| Rule | Score |
|---|---|
| move takes a token home | +1000 |
| capture (non-safe cell) | +500 per captured token |
| token enters its private home path | +150 |
| token lands on a safe square (star/start) | +100 |
| token leaves the yard | +80 |
| progress | + the token's new progress number (max 57) |
| every opponent token 1–6 cells behind the landing cell (could capture it) | −40 each |
| the token was in danger before and is safe after | +60 |

It uses the 2D board array (`isSafeTrack`) and the position helpers of `LudoLogic`; it never changes game state itself.
The AI is not ranked on the leaderboard and receives no messages (the broadcast function skips AI players).
`PLAY_AGAIN` in an AI room starts a new game immediately.

## Player leave / disconnect cleanup
`LEAVE_ROOM` and a closed socket both end in `GameManager::doLeaveRoom` → `GameRoom::removePlayer(id)`.
The old code only set `connected = false`; the player's tokens stayed in the state and `toJson()` kept sending them, so
every browser kept drawing them (the frontend was doing its job correctly). Now, for a PLAYING game:
1. the player is marked `connected = false`;
2. `Player::removeTokens()` sets all four tokens to `PROGRESS_REMOVED (-1)` (no cell, not capturable, cannot move);
3. `TurnQueue::remove(seat)` takes the seat out of the circular turn queue (the other seats keep their order);
4. if it was the leaver's turn, the pending roll and six-counter are cleared and the next seat is now at the front of the queue;
5. if only one connected player is left, the match ends and that player wins.
`toJson()` sends **no tokens** for a player who is not connected, so the browsers remove all four tokens at once
(`board.js` deletes every token element that is not in the new state). The function returns immediately when the player is
already gone, so calling it twice is harmless. In the lobby (and after a game) a leaving player is simply unlinked from the list.
A room is deleted when no human player is left.

## Voice chat (WebRTC) – added
Audio never passes through the server. `client/js/voice.js` creates one `RTCPeerConnection` per other player of the room (mesh, max 3).
The server (`GameManager::doVoice*`, state in `voice/VoiceRegistry.h`) only relays signaling inside one room:
- Client→server: `VOICE_JOIN`, `VOICE_LEAVE`, `VOICE_SIGNAL {to, signal}`, `VOICE_MIC {micOn}`.
- Server→client: `VOICE_PEERS {peers}`, `VOICE_PEER_JOINED`, `VOICE_PEER_LEFT`, `VOICE_PEER_MIC`, `VOICE_SIGNAL {from, signal}`.
- A `VOICE_SIGNAL` is delivered only when sender and target are voice members of the same room; `from` is set by the server. Leaving a room, disconnecting or deleting the room removes the player (and the room) from the registry and tells room-mates (`VOICE_PEER_LEFT`).
- Voice messages may be up to 16 KB (SDP); every other message type keeps the 4096-byte limit. Gameplay code and messages are untouched.

### HTTPS for voice chat on other devices
Browsers require a secure page for `getUserMedia`. The C++ server is unchanged; `tools/https-proxy.js` (Node, no dependencies) terminates TLS with a certificate created locally by mkcert (`setup_https.bat`) and forwards page requests and the WebSocket upgrade (wss -> ws) to the server on the same PC. `client/js/socket.js` already selects `wss://` on `https://` pages, so no client signaling change is needed. Certificates and keys live in `certs/` (git-ignored) and are never shipped.

