# LudoVerse – Project Overview

LudoVerse is a real-time multiplayer Ludo game for 2–4 players. The **backend is C++** (own WebSocket server over TCP),
the **frontend is HTML + CSS + vanilla JavaScript**. The server is the single source of truth: browsers only send
requests ("roll", "move token 2") and draw what the server says.

**Zero external libraries.** SHA-1, Base64, the WebSocket framing and a small JSON class are written in the project, so
the server builds with only a C++17 compiler (and Winsock on Windows). This was chosen because library downloads/builds
are the most common source of setup problems on Windows and the code stays fully explainable in a viva.
(The brief suggested nlohmann/json and a WebSocket library; implementing them ourselves meets the same goal and removes
dependency risk. `protocol/Json.h` can be swapped for nlohmann/json later if wanted.)

## Features
Play with Friends (create room · join by code · quick-match queue) · Play with AI (rule-based C++ opponent) · lobby with ready status · 2–4 players · server dice · captures · safe
cells · home paths · win detection · live sync · move history · heap leaderboard · play again · disconnect handling.

## Folder map
```
server/dsa/       the 7 data structures (plain header-only classes, no templates, `#ifndef` header guards)
server/game/      LudoLogic (rules) · GameRoom (one match) · GameManager (rooms, queue, leaderboard, AI ticks) · AIPlayer (AI move scoring)
server/network/   WebSocketServer (TCP sockets, handshake, frames, static files)
server/protocol/  Json.h · MessageHandler.h (message names)
server/tests/     TestDSA · TestLudoLogic · TestGameManager · TestAI · TestPlayerLeave · TestNetwork
client/           index.html · css/style.css · js/{socket,board,ui,game,app}.js
docs/             this documentation
```
