#include "GameManager.h"
#include "AIPlayer.h"
#include <cctype>

using namespace std;

GameManager::GameManager() : rng(random_device{}()), nextPlayerNumber(1), aiFailureCount(0) {}

GameManager::~GameManager() {
    for (auto& entry : rooms) delete entry.second;
}

// ------------------------------------------------------------ helpers
ClientInfo* GameManager::findClient(int connId) const {
    return clients.findByConnId(connId);
}

GameRoom* GameManager::findRoom(const string& code) const {
    auto it = rooms.find(code);
    return it == rooms.end() ? nullptr : it->second;
}

// 4 letters, no I or O (easy to confuse with 1 and 0); retried until unique.
string GameManager::makeRoomCode() {
    const string letters = "ABCDEFGHJKLMNPQRSTUVWXYZ";
    uniform_int_distribution<int> pick(0, (int)letters.size() - 1);
    while (true) {
        string code;
        for (int i = 0; i < 4; i++) code += letters[pick(rng)];
        if (rooms.find(code) == rooms.end()) return code;
    }
}

// Names come from the internet: trim, drop control characters, max 16 characters.
string GameManager::cleanName(const string& raw, const string& fallback) const {
    string out;
    int chars = 0;
    for (unsigned char ch : raw) {
        if (ch < 0x20 || ch == 0x7F) continue;
        bool continuation = (ch & 0xC0) == 0x80;       // UTF-8 continuation byte
        if (!continuation) { if (chars >= 16) break; chars++; }
        out += (char)ch;
    }
    size_t a = out.find_first_not_of(' ');
    if (a == string::npos) return fallback;
    size_t b = out.find_last_not_of(' ');
    return out.substr(a, b - a + 1);
}

void GameManager::send(Out& out, int connId, const Json& msg) const {
    Outgoing o; o.connId = connId; o.text = msg.dump();
    out.push_back(o);
}

void GameManager::broadcast(Out& out, GameRoom* room, const Json& msg, const string& exceptId) const {
    string text = msg.dump();
    for (PlayerNode* node = room->playerList().getHead(); node != nullptr; node = node->next) {
        const Player& p = node->data;
        if (!p.connected || p.isAI || p.id == exceptId) continue;   // the AI has no browser to send to
        Outgoing o;
        o.connId = p.connId;
        o.text = text;
        out.push_back(o);
    }
}

void GameManager::sendState(Out& out, GameRoom* room) const {
    broadcast(out, room, room->toJson());
}

Json GameManager::leaderboardJson() const {
    LeaderboardEntry top[20];
    int n = leaderboard.topN(20, top);                // heap extraction, best first
    Json arr = Json::array();
    for (int i = 0; i < n; i++) {
        Json e = Json::object();
        e.set("rank", i + 1); e.set("name", top[i].name); e.set("score", top[i].score);
        e.set("wins", top[i].wins); e.set("games", top[i].games);
        arr.push(e);
    }
    Json j = Msg::make(Msg::LEADERBOARD);
    j.set("entries", arr);
    return j;
}

// The 2D board array turned into JSON so the browser can draw the SAME board.
Json GameManager::boardJson() const {
    Json grid = Json::array();
    for (int r = 0; r < BoardArray::SIZE; r++) {
        Json row = Json::array();
        for (int c = 0; c < BoardArray::SIZE; c++) row.push(layout.cells[r][c]);
        grid.push(row);
    }
    Json yards = Json::array();
    for (int s = 0; s < 4; s++) {
        Json slots = Json::array();
        for (int t = 0; t < 4; t++) {
            Json cell = Json::object();
            cell.set("row", layout.yardRow[s][t]); cell.set("col", layout.yardCol[s][t]);
            slots.push(cell);
        }
        yards.push(slots);
    }
    Json b = Json::object();
    b.set("size", BoardArray::SIZE); b.set("grid", grid); b.set("yards", yards);
    return b;
}

// ------------------------------------------------------------ connection events
vector<Outgoing> GameManager::onConnect(int connId) {
    Out out;
    ClientInfo c;
    c.connId = connId;
    c.playerId = "P" + to_string(100 + nextPlayerNumber++);
    c.name = "";
    clients.insertBack(c);                                 // ClientLinkedList: insert node
    Json j = Msg::make(Msg::CONNECTED);
    j.set("playerId", c.playerId);
    j.set("board", boardJson());
    send(out, connId, j);
    return out;
}

vector<Outgoing> GameManager::onDisconnect(int connId) {
    Out out;
    ClientInfo* c = findClient(connId);
    if (!c) return out;
    if (c->inQueue) { matchQueue.removeValue(connId); c->inQueue = false; }
    if (!c->roomCode.empty()) doLeaveRoom(*c, out, false);
    clients.removeByConnId(connId);                        // linked list: unlink the node
    sendQueueStatus(out);
    return out;
}

// ------------------------------------------------------------ message routing
vector<Outgoing> GameManager::onMessage(int connId, const string& text) {
    Out out;
    ClientInfo* c = findClient(connId);
    if (!c) return out;

    // Gameplay messages stay limited to 4096 bytes. Only voice signaling (WebRTC SDP) may be larger.
    const size_t MAX_VOICE_MESSAGE = 16384;
    if (text.size() > MAX_VOICE_MESSAGE) { send(out, connId, Msg::makeError("Message too large.")); return out; }
    Json m;
    if (!Json::parse(text, m) || !m.isObject() || !m.get("type").isString()) {
        send(out, connId, Msg::makeError("Invalid message: expected a JSON object with a type."));
        return out;
    }
    string type = m.get("type").asString();
    if (text.size() > 4096 && type.compare(0, 6, "VOICE_") != 0) {
        send(out, connId, Msg::makeError("Message too large."));
        return out;
    }

    // Security: the server knows who you are from the CONNECTION. If the client
    // claims a different playerId / roomCode we refuse.
    if (m.has("playerId") && m.get("playerId").asString() != c->playerId) {
        send(out, connId, Msg::makeError("playerId does not match this connection."));
        return out;
    }
    bool codeIsTarget = (type == Msg::JOIN_ROOM);
    if (!codeIsTarget && m.has("roomCode") && !c->roomCode.empty() &&
        m.get("roomCode").asString() != c->roomCode) {
        send(out, connId, Msg::makeError("You are not in that room."));
        return out;
    }

    if (type == Msg::PING) send(out, connId, Msg::make(Msg::PONG));
    else if (type == Msg::CREATE_ROOM) doCreateRoom(*c, m, out);
    else if (type == Msg::JOIN_ROOM) doJoinRoom(*c, m, out);
    else if (type == Msg::JOIN_QUEUE) doJoinQueue(*c, m, out);
    else if (type == Msg::LEAVE_QUEUE) doLeaveQueue(*c, out);
    else if (type == Msg::LEAVE_ROOM) doLeaveRoom(*c, out, true);
    else if (type == Msg::PLAYER_READY) doReady(*c, m, out);
    else if (type == Msg::START_GAME) doStart(*c, out);
    else if (type == Msg::ROLL_DICE) doRoll(*c, out);
    else if (type == Msg::MOVE_TOKEN) doMove(*c, m, out);
    else if (type == Msg::PLAY_AGAIN) doPlayAgain(*c, out);
    else if (type == Msg::CREATE_AI_ROOM) doCreateAIRoom(*c, m, out);
    else if (type == Msg::GET_LEADERBOARD) send(out, connId, leaderboardJson());
    else if (type == Msg::GET_NAME_SUGGESTIONS) doGetNameSuggestions(*c, m, out);
    else if (type == Msg::VOICE_JOIN) doVoiceJoin(*c, out);
    else if (type == Msg::VOICE_LEAVE) doVoiceLeave(*c, out);
    else if (type == Msg::VOICE_SIGNAL) doVoiceSignal(*c, m, out);
    else if (type == Msg::VOICE_MIC) doVoiceMic(*c, m, out);
    else send(out, connId, Msg::makeError("Unknown message type: " + type.substr(0, 30)));
    return out;
}

// ------------------------------------------------------------ rooms
void GameManager::joinRoom(ClientInfo& c, GameRoom* room, Out& out) {
    string err;
    if (!room->addPlayer(c.playerId, c.name, c.connId, err)) {
        send(out, c.connId, Msg::makeError(err));
        return;
    }
    c.roomCode = room->code();
    rememberPlayerName(c);                            // the name was accepted: save it for autocomplete
    Player* me = room->findPlayer(c.playerId);

    Json joined = Msg::make(Msg::ROOM_JOINED);
    joined.set("roomCode", room->code()); joined.set("playerId", c.playerId);
    joined.set("name", c.name); joined.set("seat", me->seat);
    send(out, c.connId, joined);

    Json notice = Msg::make(Msg::PLAYER_JOINED);
    notice.set("roomCode", room->code()); notice.set("playerId", c.playerId); notice.set("name", c.name);
    broadcast(out, room, notice, c.playerId);
    sendState(out, room);
}

void GameManager::doCreateRoom(ClientInfo& c, const Json& m, Out& out) {
    if (!c.roomCode.empty() || c.inQueue) { send(out, c.connId, Msg::makeError("Leave your current room or queue first.")); return; }
    c.name = cleanName(m.get("name").asString(), "Player" + c.playerId.substr(1));
    GameRoom* room = new GameRoom(makeRoomCode(), false);
    rooms[room->code()] = room;
    joinRoom(c, room, out);
}

void GameManager::doJoinRoom(ClientInfo& c, const Json& m, Out& out) {
    if (!c.roomCode.empty() || c.inQueue) { send(out, c.connId, Msg::makeError("Leave your current room or queue first.")); return; }
    string code = m.get("roomCode").asString();
    for (size_t i = 0; i < code.size(); i++)
        code[i] = (char)toupper((unsigned char)code[i]);
    GameRoom* room = findRoom(code);
    if (!room) { send(out, c.connId, Msg::makeError("Room \"" + code.substr(0, 8) + "\" does not exist.")); return; }
    c.name = cleanName(m.get("name").asString(), "Player" + c.playerId.substr(1));
    joinRoom(c, room, out);
}

void GameManager::doLeaveRoom(ClientInfo& c, Out& out, bool notifyLeaver) {
    GameRoom* room = findRoom(c.roomCode);
    if (!room) { if (notifyLeaver) send(out, c.connId, Msg::makeError("You are not in a room.")); return; }
    Player* p = room->findPlayer(c.playerId);
    string leavingName = p ? p->name : c.name;

    voiceCleanup(c, out);                         // close this player's voice chat first (peers hear VOICE_PEER_LEFT)
    room->removePlayer(c.playerId);
    c.roomCode.clear();
    if (notifyLeaver) send(out, c.connId, Msg::make(Msg::LEFT_ROOM));

    if (room->humanCount() == 0) {                // no human left (an AI alone cannot play): delete the room
        voice.dropRoom(room->code());             // a closed room leaves nothing behind in the voice registry
        rooms.erase(room->code());
        delete room;
        return;
    }
    Json notice = Msg::make(Msg::PLAYER_LEFT);
    notice.set("roomCode", room->code()); notice.set("playerId", c.playerId); notice.set("name", leavingName);
    broadcast(out, room, notice);
    finishIfNeeded(room, out);                    // maybe the last remaining player just won
    sendState(out, room);
}

void GameManager::doReady(ClientInfo& c, const Json& m, Out& out) {
    GameRoom* room = findRoom(c.roomCode);
    if (!room) { send(out, c.connId, Msg::makeError("You are not in a room.")); return; }
    string err;
    if (!room->setReady(c.playerId, m.get("ready").asBool(true), err)) { send(out, c.connId, Msg::makeError(err)); return; }
    sendState(out, room);
}

void GameManager::doStart(ClientInfo& c, Out& out) {
    GameRoom* room = findRoom(c.roomCode);
    if (!room) { send(out, c.connId, Msg::makeError("You are not in a room.")); return; }
    string err;
    if (!room->startGame(c.playerId, err)) { send(out, c.connId, Msg::makeError(err)); return; }
    sendState(out, room);
}

void GameManager::doRoll(ClientInfo& c, Out& out) {
    GameRoom* room = findRoom(c.roomCode);
    if (!room) { send(out, c.connId, Msg::makeError("You are not in a room.")); return; }
    string err;
    if (!room->rollDice(c.playerId, err)) { send(out, c.connId, Msg::makeError(err)); return; }
    broadcast(out, room, room->diceResultJson());
    sendState(out, room);
}

void GameManager::doMove(ClientInfo& c, const Json& m, Out& out) {
    GameRoom* room = findRoom(c.roomCode);
    if (!room) { send(out, c.connId, Msg::makeError("You are not in a room.")); return; }
    if (m.get("tokenId").getType() != Json::Number) { send(out, c.connId, Msg::makeError("tokenId is required.")); return; }
    string err;
    if (!room->moveToken(c.playerId, m.get("tokenId").asInt(-1), err)) { send(out, c.connId, Msg::makeError(err)); return; }
    sendState(out, room);
    finishIfNeeded(room, out);
}

void GameManager::doPlayAgain(ClientInfo& c, Out& out) {
    GameRoom* room = findRoom(c.roomCode);
    if (!room) { send(out, c.connId, Msg::makeError("You are not in a room.")); return; }
    string err;
    if (!room->playAgain(c.playerId, err)) { send(out, c.connId, Msg::makeError(err)); return; }
    if (room->hasAI()) {                          // an AI match has no lobby: start the next game at once
        room->readyAllAI();
        room->startGame(room->hostId(), err);
    }
    sendState(out, room);
}

// When a game has just ended: update the heap leaderboard ONCE and send GAME_OVER.
void GameManager::finishIfNeeded(GameRoom* room, Out& out) {
    if (room->status() != GameRoom::FINISHED || room->resultsRecorded()) return;
    room->markResultsRecorded();
    for (PlayerNode* node = room->playerList().getHead(); node != nullptr; node = node->next) {
        const Player& p = node->data;
        if (p.isAI) continue;                     // only human players are ranked
        leaderboard.recordResult(p.name, room->pointsFor(p), p.id == room->winner());
    }
    Json over = room->gameOverJson();
    over.set("leaderboard", leaderboardJson().get("entries"));
    broadcast(out, room, over);
}

// ------------------------------------------------------------ matchmaking
void GameManager::doJoinQueue(ClientInfo& c, const Json& m, Out& out) {
    if (!c.roomCode.empty() || c.inQueue) { send(out, c.connId, Msg::makeError("Leave your current room or queue first.")); return; }
    c.name = cleanName(m.get("name").asString(), "Player" + c.playerId.substr(1));
    c.inQueue = true;
    rememberPlayerName(c);
    matchQueue.enqueue(c.connId);                          // FIFO: joins at the rear
    processQueue(out);
    sendQueueStatus(out);
}

void GameManager::doLeaveQueue(ClientInfo& c, Out& out) {
    if (!c.inQueue) { send(out, c.connId, Msg::makeError("You are not in the queue.")); return; }
    matchQueue.removeValue(c.connId);
    c.inQueue = false;
    Json j = Msg::make(Msg::QUEUE_STATUS);
    j.set("inQueue", false);
    send(out, c.connId, j);
    sendQueueStatus(out);
}

// processQueue: players leave the FRONT of the queue first (FIFO). They fill an
// open matchmaking room, or two waiting players open a new one.
void GameManager::processQueue(Out& out) {
    while (!matchQueue.isEmpty()) {
        GameRoom* open = nullptr;
        for (auto& entry : rooms)
            if (entry.second->isMatchmade() && entry.second->status() == GameRoom::LOBBY && !entry.second->isFull()) {
                open = entry.second; break;
            }
        if (!open && matchQueue.size() < 2) break;         // need 2 players to open a room
        if (!open) { open = new GameRoom(makeRoomCode(), true); rooms[open->code()] = open; }

        int connId = -1;
        matchQueue.dequeue(connId);
        ClientInfo* c = findClient(connId);
        if (!c) { if (open->playerCount() == 0) { rooms.erase(open->code()); delete open; } continue; }
        c->inQueue = false;
        joinRoom(*c, open, out);
        Json status = Msg::make(Msg::QUEUE_STATUS);
        status.set("inQueue", false); status.set("matched", true);
        send(out, connId, status);
    }
}

void GameManager::sendQueueStatus(Out& out) {
    int n = matchQueue.size();
    for (int i = 0; i < n; i++) {
        int connId = -1;
        if (!matchQueue.peekAt(i, connId)) break;
        Json j = Msg::make(Msg::QUEUE_STATUS);
        j.set("inQueue", true); j.set("position", i + 1); j.set("size", n);
        send(out, connId, j);
    }
}

// ------------------------------------------------------------ AI matches
// CREATE_AI_ROOM: one human + 1..3 computer players. The game starts immediately.
void GameManager::doCreateAIRoom(ClientInfo& c, const Json& m, Out& out) {
    if (!c.roomCode.empty() || c.inQueue) { send(out, c.connId, Msg::makeError("Leave your current room or queue first.")); return; }
    int aiCount = m.has("aiCount") ? m.get("aiCount").asInt(1) : 1;
    if (aiCount < 1 || aiCount > 3) { send(out, c.connId, Msg::makeError("Choose 1 to 3 AI opponents.")); return; }
    c.name = cleanName(m.get("name").asString(), "Player" + c.playerId.substr(1));

    GameRoom* room = new GameRoom(makeRoomCode(), false);
    rooms[room->code()] = room;
    string err;
    room->addPlayer(c.playerId, c.name, c.connId, err);          // the human is the host (seat 0)
    for (int i = 0; i < aiCount; i++) {
        string aiId = "AI" + to_string(100 + nextPlayerNumber++);   // own player id, e.g. "AI103"
        string aiName = (i == 0) ? "Ludo AI" : "Ludo AI " + to_string(i + 1);
        room->addAIPlayer(aiId, aiName, err);
    }
    c.roomCode = room->code();
    rememberPlayerName(c);
    room->startGame(c.playerId, err);

    Json joined = Msg::make(Msg::ROOM_JOINED);
    joined.set("roomCode", room->code()); joined.set("playerId", c.playerId);
    joined.set("name", c.name); joined.set("seat", 0);
    send(out, c.connId, joined);
    sendState(out, room);
}

// ------------------------------------------------------------ name autocomplete (Trie)
int GameManager::loadSavedNames(const string& filePath) {
    namesFilePath = filePath;
    return playerNames.loadNamesFromFile(filePath);
}

// Called when a player's name has been accepted (room created/joined, queue joined,
// AI match started). New names go into the Trie AND into names.txt; a name that is
// already in the Trie is not saved again (no duplicates).
void GameManager::rememberPlayerName(const ClientInfo& c) {
    string fallbackName = "Player" + c.playerId.substr(1);
    if (c.name == fallbackName) return;                    // the player typed nothing: do not save the default
    bool isNewName = playerNames.insert(c.name);
    if (isNewName && !namesFilePath.empty())
        NameTrie::appendNameToFile(namesFilePath, c.name);
}

// GET_NAME_SUGGESTIONS {prefix:"Ali"} -> NAME_SUGGESTIONS {prefix:"Ali", names:["Ali","Ali Khan",...]}
// The prefix is sent back so the browser can ignore an old answer if the user kept typing.
void GameManager::doGetNameSuggestions(ClientInfo& c, const Json& m, Out& out) {
    string typedText = m.get("prefix").asString();
    size_t firstNonSpace = typedText.find_first_not_of(' ');
    string prefix = (firstNonSpace == string::npos) ? "" : typedText.substr(firstNonSpace);

    Json names = Json::array();
    if (!prefix.empty() && (int)prefix.size() <= NameTrie::MAX_NAME_BYTES) {
        vector<string> matches = playerNames.findNamesWithPrefix(prefix, MAX_NAME_SUGGESTIONS);
        for (size_t i = 0; i < matches.size(); i++) names.push(matches[i]);
    }
    Json reply = Msg::make(Msg::NAME_SUGGESTIONS);
    reply.set("prefix", typedText);
    reply.set("names", names);
    send(out, c.connId, reply);
}

// onTick: look at every AI room. All decisions are made from the CURRENT room state, so an
// old, stale action can never happen: if the game ended or was reset, nothing is done.
vector<Outgoing> GameManager::onTick(long long nowMs) {
    Out out;
    for (map<string, GameRoom*>::iterator it = rooms.begin(); it != rooms.end(); ++it)
        runAIStep(it->second, nowMs, out);
    return out;
}

void GameManager::runAIStep(GameRoom* room, long long nowMs, Out& out) {
    if (!room->hasAI()) return;
    if (!room->currentIsAI()) { room->clearAiTimer(); return; }        // not an AI turn (or no running game)
    if (!room->aiTimerIsSet()) { room->setAiTimer(nowMs + AI_DELAY_MS); return; }   // start "thinking"
    if (nowMs < room->aiDueTime()) return;                             // still thinking
    room->clearAiTimer();                                              // act exactly ONE step

    Player* ai = room->findPlayer(room->currentPlayerId());
    string err;
    if (!room->awaitingMoveFlag()) {
        // Step 1: roll the dice with the normal server-side dice (may also pass the turn).
        if (!room->rollDice(ai->id, err)) { aiFailureCount++; return; }
        broadcast(out, room, room->diceResultJson());
        sendState(out, room);
    } else {
        // Step 2: choose a legal token and play it through the normal move function.
        Player* all[MAX_PLAYERS];
        int n = room->playerArray(all);
        int token = AIPlayer::chooseToken(*ai, room->lastDice(), all, n, room->rules());
        if (token < 0 || !room->moveToken(ai->id, token, err)) { aiFailureCount++; return; }
        sendState(out, room);
        finishIfNeeded(room, out);
    }
}

// ------------------------------------------------------------ voice chat signaling
// The audio itself flows directly between browsers (WebRTC). The server only passes small
// JSON messages (SDP offers/answers and ICE candidates) between players of the SAME room.
// Who a message comes from is taken from the CONNECTION, never from the message.

// Sends msg to every voice member of the room (except exceptId).
void GameManager::voiceTellRoom(Out& out, GameRoom* room, const Json& msg, const string& exceptId) {
    string text = msg.dump();
    for (PlayerNode* node = room->playerList().getHead(); node != nullptr; node = node->next) {
        const Player& p = node->data;
        if (!p.connected || p.isAI || p.id == exceptId || !voice.isMember(p.id)) continue;
        Outgoing o;
        o.connId = p.connId;
        o.text = text;
        out.push_back(o);
    }
}

// VOICE_JOIN: the browser tells the server it takes part in this room's voice chat.
// The newcomer gets the list of the others (VOICE_PEERS) and starts the connections to them;
// the others hear VOICE_PEER_JOINED. No microphone is involved yet.
void GameManager::doVoiceJoin(ClientInfo& c, Out& out) {
    GameRoom* room = findRoom(c.roomCode);
    if (!room) { send(out, c.connId, Msg::makeError("Join a room before using voice chat.")); return; }
    voice.join(c.playerId, room->code());

    Json peers = Json::array();
    vector<string> others = voice.peersOf(c.playerId);
    for (size_t i = 0; i < others.size(); i++) {
        if (!room->hasPlayer(others[i])) continue;
        Json e = Json::object();
        e.set("playerId", others[i]);
        e.set("micOn", voice.micOn(others[i]));
        peers.push(e);
    }
    Json list = Msg::make(Msg::VOICE_PEERS);
    list.set("roomCode", room->code());
    list.set("peers", peers);
    send(out, c.connId, list);

    Json notice = Msg::make(Msg::VOICE_PEER_JOINED);
    notice.set("playerId", c.playerId);
    notice.set("micOn", false);
    voiceTellRoom(out, room, notice, c.playerId);
}

void GameManager::doVoiceLeave(ClientInfo& c, Out& out) {
    voiceCleanup(c, out);
}

// Forget the player's voice state and tell room-mates to close their connection to them.
void GameManager::voiceCleanup(ClientInfo& c, Out& out) {
    if (!voice.leave(c.playerId)) return;
    GameRoom* room = findRoom(c.roomCode);
    if (!room) return;
    Json notice = Msg::make(Msg::VOICE_PEER_LEFT);
    notice.set("playerId", c.playerId);
    voiceTellRoom(out, room, notice, c.playerId);
}

// VOICE_SIGNAL {to, signal}: relay to ONE player, only if both are voice members of the same room.
void GameManager::doVoiceSignal(ClientInfo& c, const Json& m, Out& out) {
    string to = m.get("to").asString();
    const Json& signal = m.get("signal");
    if (to.empty() || !signal.isObject() || to == c.playerId) return;           // malformed: ignore quietly
    GameRoom* room = findRoom(c.roomCode);
    if (!room || !voice.sameRoom(c.playerId, to) || !room->hasPlayer(to)) return;   // other room / unknown: drop
    Player* target = room->findPlayer(to);
    if (!target || !target->connected || target->isAI) return;

    Json relay = Msg::make(Msg::VOICE_SIGNAL);
    relay.set("from", c.playerId);               // set by the server, so it cannot be faked
    relay.set("signal", signal);
    send(out, target->connId, relay);
}

// VOICE_MIC {micOn}: tell the room-mates whether this player's microphone is on (for the icons).
void GameManager::doVoiceMic(ClientInfo& c, const Json& m, Out& out) {
    GameRoom* room = findRoom(c.roomCode);
    if (!room || !voice.setMic(c.playerId, m.get("micOn").asBool(false))) return;
    Json notice = Msg::make(Msg::VOICE_PEER_MIC);
    notice.set("playerId", c.playerId);
    notice.set("micOn", voice.micOn(c.playerId));
    voiceTellRoom(out, room, notice, c.playerId);
}
