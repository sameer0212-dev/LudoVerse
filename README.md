# LudoVerse – Multiplayer Ludo (C++ server + HTML/CSS/JS client)

Real-time Ludo for 2–4 players over WebSockets (TCP), with a **Play with Friends** mode and a **Play with AI** mode (a rule-based opponent written in C++). The C++ server holds all rules and state; the browser only draws.
No external libraries are needed: WebSocket, SHA-1, Base64 and JSON are implemented in the project.

## 1. Requirements
- **Windows:** a C++17 compiler – either **MinGW-w64 g++** (e.g. from MSYS2, `pacman -S mingw-w64-ucrt-x86_64-gcc`) or **Visual Studio 2019/2022 Build Tools (MSVC)**. **CMake 3.10+** is optional.
- **Linux/macOS:** `g++` (or clang++) with C++17 and pthreads.
- Any modern browser (Chrome, Edge, Firefox, Safari).

## 2. Build
**Windows – easiest (MinGW, no CMake):** open a terminal in the project folder and run
```
build_windows_mingw.bat
```
**Windows/Linux – CMake:**
```
cd server
cmake -S . -B ../build
cmake --build ../build --config Release
```
(Visual Studio puts the exe in `build\Release\ludoverse_server.exe`.)

**Linux/macOS – quick script that also runs all tests:** `./build_and_test.sh`

## 3. Run
```
build\ludoverse_server.exe          (Windows)      build/ludoverse_server   (Linux/macOS)
```
Optional: `ludoverse_server.exe 9000` (other port), `ludoverse_server.exe 8080 path\to\client` and `ludoverse_server.exe 8080 path\to\client path\to\names.txt`.
Player names for autocomplete are saved in `names.txt` in the project folder (next to `client/`); it is created the first time a name is submitted.
The server finds the `client/` folder automatically if you start it from the project root, `server/` or `build/`.

## 4. Open the game
The C++ server also serves the website. Open **http://localhost:8080** in a browser. (Opening `client/index.html` directly also works; type the server address in the box that appears.)

## 5. Play with several browser windows on one PC
1. Window A: *Create Room* → enter name → note the 4-letter code.
2. Window B (new window or private window): *Join Room* → name + code. (Use *Find Match* in two windows to try matchmaking.)
3. Window B presses **I'm ready**; Window A presses **Start Game**.
4. Players take turns: **Roll Dice**, then click a glowing token. Both windows update instantly.

## 6. Play on different computers (same Wi-Fi / LAN)
1. On the PC running the server find its IP: `ipconfig` (Windows) → *IPv4 Address*, e.g. `192.168.1.25`; (Linux: `hostname -I`).
2. **Allow the server through the firewall:** on first start Windows asks – tick *Private networks* → Allow. (Or allow TCP port 8080.)
3. On other PCs/phones connected to the same Wi-Fi open `http://192.168.1.25:8080`, join with the room code.
4. If it does not connect: check both devices are on the same network, guest-Wi-Fi/"client isolation" is off, and the firewall rule exists.

## 7. Tests
`./build_and_test.sh` (Linux/macOS), or with CMake: `ctest --test-dir ../build -C Release --output-on-failure`.
| Test | Covers |
|---|---|
| TestDSA | IntQueue, TurnQueue wrap-around, PlayerLinkedList and ClientLinkedList head/middle/tail removal, MoveHistoryStack, MaxHeap, Graph BFS/DFS, BoardArray |
| TestLudoLogic | dice, leaving yard, invalid moves, capture, safe cells, home path, win, turn switching, 3 sixes, disconnect skipping |
| TestGameManager | whole JSON protocol without a network, matchmaking FIFO, invalid input, full random games to a winner (2/3/4 players), leaderboard |
| TestAI | AI move scoring (win > capture > safe > bring out > progress, danger), 3000 random positions (never illegal), AI match creation, AI turns with a fake clock, extra turns, no-legal-move turns, match end, full games vs 1/2/3 AIs, normal rooms unaffected |
| TestPlayerLeave | tokens removed for every player, current / non-current player leaving, 3- and 4-player matches, repeated cleanup, no turn for departed players, match end, LEAVE_ROOM vs disconnect |
| TestNetwork | real TCP clients (including an AI match driven by the server's tick thread): handshake (RFC + SHA-1 test vectors), frame decoding, HTTP files + path traversal, 12 clients, two clients sharing the same state, fragmented messages, close frames, name autocomplete, disconnect, stop() waking clients |
| TestNameTrie | Trie insert/contains, prefix search order and limit, duplicate and empty names, names.txt load/save (missing file, blank lines, CRLF), GET_NAME_SUGGESTIONS, names after a restart |

## 8. Documentation (`docs/`)
PROJECT_OVERVIEW · ARCHITECTURE · DSA_EXPLANATION · SOCKET_PROGRAMMING · GAME_RULES · **VIVA_PREPARATION** (57 Q&A).

## Code style
No C++ templates anywhere (each data structure is a concrete class), no lambdas, and traditional `#ifndef LUDOVERSE_..._H` header guards in every header.
Every `.cpp` file has `using namespace std;` after its includes and uses unqualified standard names (`string`, `cout`, ...). **Headers never contain `using namespace std;`** and keep explicit `std::` names.

## Play with AI
Home page → *Play with AI* → enter your name, choose 1–3 AI opponents → *Start match*. "Ludo AI" rolls and moves by itself after a short "thinking" delay; you see its dice and moves like any other player. How it works: `docs/ARCHITECTURE.md`.

## Honest testing notes
Developed and tested on Linux with g++ 13: all six test suites pass (465 checks), the new suites also pass under AddressSanitizer/UBSan, and Chromium runs covered lobby, moves, the AI match, a 3-player match where one player leaves, forfeit win and the leaderboard with no JS errors.
The Windows MinGW build script and the Winsock code path (`#ifdef _WIN32`) were reviewed but **not executed in the Linux development environment**; please run `build_windows_mingw.bat` on your PC. The CMake file is optional and was also not run here.
