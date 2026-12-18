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

## Voice chat (microphone) – new
Players in the same room can talk to each other. Open a room with friends, tap the **microphone icon next to your own name** (lobby or game screen), allow the browser's microphone prompt, and everyone in the room hears you. Tap it again to mute. Tapping another player's icon mutes *them* – only for you.
Voice chat is not shown in matches against the computer (Play with AI).

**How it works**
- Audio is sent **directly between the browsers** with WebRTC (Opus audio, `RTCPeerConnection`). The C++ server never receives or stores audio.
- The existing WebSocket connection is only used for *signaling*: small JSON messages `VOICE_JOIN`, `VOICE_SIGNAL` (SDP offer/answer + ICE candidates), `VOICE_MIC`, `VOICE_LEAVE`, answered with `VOICE_PEERS`, `VOICE_PEER_JOINED`, `VOICE_PEER_LEFT`, `VOICE_PEER_MIC`. The server only relays a signal if sender and receiver are both voice members of the **same room** (the sender id is taken from the connection, so it cannot be faked). Gameplay messages are unchanged.
- A full **mesh** is used: with 2–4 players every browser has one connection to each other player (at most 3). The player who arrives later sends the offers, so two players never "collide".
- Joining a room only prepares listen-only connections. **The microphone is never opened until you tap your own mic icon.** Muting stops the microphone track completely (the browser's recording indicator goes off). Your own voice is never played back to you, and nothing is recorded or saved.
- Icons: mic (green) = on, crossed mic = off, brass ring = speaking, crossed speaker = muted by you, pulsing = waiting for permission/connecting. A status line under the player list shows *Connecting audio… / Reconnecting audio… / Retry / Enable sound*.
- Errors (permission denied, no microphone, microphone busy, permission revoked, ICE failure, blocked autoplay) only show a message – the game itself keeps working.

**Build and run on Windows with MinGW**
1. `build_windows_mingw.bat` (same as before – the new voice code is header-only, there is nothing new to link). **You must rebuild**: an old `ludoverse_server.exe` does not know the voice messages. (The old prebuilt exe was removed from `build/` for that reason.)
2. `build\ludoverse_server.exe`, then open `http://localhost:8080`. Open a second window, join the same room code, tap the mic icons. (For microphones on *other laptops* use HTTPS, see "Voice chat over HTTPS" below.)

**Microphone permission – a secure page is required**
Browsers only give a page the microphone on **https://** or on **localhost**. Therefore:
- `http://localhost:8080` (same PC, plain HTTP): works at once. Click *Allow* in the browser prompt. Use headphones to avoid echo when testing with two tabs.
- `http://192.168.x.x:8080` (another laptop, plain HTTP): the game works and that laptop can **listen**, but its browser refuses the **microphone**, and LudoVerse tells the player to use the HTTPS address. For microphones on other laptops use HTTPS: see the next section. (Browser flags are *not* needed and not recommended.)
- If you pressed *Block*: click the padlock icon left of the address bar → *Site settings → Microphone → Allow*, reload, tap the mic again.

## Voice chat over HTTPS (needed for microphones on other laptops) – Windows
The C++ server stays exactly as it is (plain HTTP/WebSocket). A small HTTPS "front door" (`tools/https-proxy.js`, needs Node.js, no npm packages) runs on the same PC, accepts `https://` and `wss://` from the browsers and forwards everything to the server:
`browser ──https/wss──▶ https-proxy.js (port 8443) ──http/ws, same PC only──▶ ludoverse_server.exe (port 8080)`
Voice audio itself still goes directly between the browsers (WebRTC). The existing HTTP address keeps working too (use it for localhost).

**One-time setup on the host PC (the PC that runs the server)**
1. Install **Node.js LTS** (https://nodejs.org) – only used for the HTTPS front door.
2. Install **mkcert** (a small tool that makes local development certificates): in a terminal run `winget install FiloSottile.mkcert` (or `choco install mkcert`, or download `mkcert-…-windows-amd64.exe` from https://github.com/FiloSottile/mkcert/releases, rename it `mkcert.exe` and put it in a folder on your PATH). Open a **new** terminal afterwards.
3. Build the server as usual (`build_windows_mingw.bat`).
4. Run **`setup_https.bat`** in the project folder. It detects your Wi-Fi/LAN address, runs `mkcert -install` (confirm the Windows prompt – this makes *this* PC trust the certificate) and creates `certs\server.pem` + `certs\server-key.pem` for `localhost`, your LAN address and the PC name. It also copies the public file `certs\rootCA.pem` for the other laptops.
   Manual equivalent: `mkcert -install` then `mkcert -cert-file certs\server.pem -key-file certs\server-key.pem localhost 127.0.0.1 ::1 192.168.1.25` (use your own IPv4 address from `ipconfig`).
   **Run `setup_https.bat` again whenever the PC's LAN address changes** (DHCP); the other laptops do not need to import anything again.
5. Allow Windows Firewall access when asked (*Private networks*) for the game server (port 8080) and for Node.js (port 8443).

**Start it (every time)**
- Run **`start_https.bat`**. It opens the game server in one window and starts the HTTPS front door in the other. It prints, for example, `Other laptops open: https://192.168.1.25:8443`.
- Manual equivalent: start `build\ludoverse_server.exe`, then `node tools\https-proxy.js` (options: `--cert`, `--key`, `--listen 8443`, `--target 8080`).

**Trust the certificate on every other laptop/device (once per device)**
The other laptops must trust the mkcert *root certificate* (`certs\rootCA.pem` from the host; copy it by USB stick, shared folder or chat). It is a public certificate and safe to copy. **Never copy `rootCA-key.pem` (in the folder shown by `mkcert -CAROOT`) or `certs\server-key.pem`.**
- **Windows (Chrome/Edge):** double-click `rootCA.pem` → *Install Certificate* → *Current User* → *Place all certificates in the following store* → **Trusted Root Certification Authorities** → Finish → confirm. (Or in a terminal: `certutil -user -addstore Root rootCA.pem`.) Restart the browser.
- **Firefox (any OS):** *Settings → Privacy & Security → Certificates → View Certificates → Authorities → Import…* → tick "Trust this CA to identify websites".
- **macOS:** open the file (Keychain Access), then double-click the certificate → *Trust* → "Always Trust".
- **Android:** *Settings → Security → Encryption & credentials → Install a certificate → CA certificate*. **iPhone/iPad:** send the file to the device, install the profile, then *Settings → General → About → Certificate Trust Settings* and switch it on.
- Only import it on devices you control, and remove it when you no longer need it (`mkcert -uninstall` on the host; delete the certificate on the other devices). Anyone who has the CA *key* could create certificates your devices trust – that is why the key stays on the host and is never shared.
- Without trusting the certificate the browser shows "Your connection is not private" – do not click through it for the microphone: the page must be trusted for the microphone to work.

**Play with voice on two (or more) laptops**
1. Host laptop: open `https://localhost:8443` (or the LAN address shown by the proxy), create a room. Share the room code.
2. Second laptop (same Wi-Fi): open `https://192.168.1.25:8443` (the host's address, shown in the host's console), choose *Join*, enter the code.
3. Both tap the **microphone icon next to their own name** and click *Allow*. Speak: the other player hears you, and the ring around your icon lights up on both screens. Use headphones to avoid echo.
4. Tap the icon again to mute (the browser's recording indicator turns off).

**Verify that everything works**
- *Padlock without warning* in the address bar on both laptops, and the voice line under the player list reads "Voice connected".
- *WSS:* open the browser developer tools (F12) → *Network* → *WS*: the connection is `wss://192.168.1.25:8443/`. In the console `isSecureContext` returns `true`.
- *Microphone:* the browser asks for permission when you tap the mic icon; after *Allow*, the icon turns green. If it says the microphone needs a secure page, you are on an `http://` address – use the `https://…:8443` one.
- *Both can hear each other:* one laptop speaks, the other hears it and sees the speaking ring; then swap. Mute one side: the other no longer hears it. In Chrome you can also open `chrome://webrtc-internals` and watch *bytesReceived* grow for the audio stream.
- Automatic check (needs Node + Playwright, see `voice-tests/README.txt`): `HTTPS_URL=https://192.168.1.25:8443 node voice-tests/voice-e2e-https.js`.

**HTTPS troubleshooting**
- *Page does not load on the other laptop:* both laptops must be on the same Wi-Fi/LAN; some guest networks/routers isolate devices ("AP/client isolation"). Check the Windows Firewall rule for port 8443.
- *"Not private" warning:* the CA was not imported on that device/browser (Firefox has its own store), or you opened a different address than the one in the certificate (re-run `setup_https.bat` after the IP changed).
- *Port 8443 in use:* `node tools\https-proxy.js --listen 9443` and set `httpsPort: 9443` in `client/js/voice-config.js` (used only in messages).
- Voice connects but there is no sound: tap *Enable sound* (autoplay rule). If players are on different networks (not the same Wi-Fi) a TURN relay may be needed (below).

**STUN / TURN configuration** – `client/js/voice-config.js`
- Default: public Google STUN servers (`stun.l.google.com:19302`). They need internet access and cost nothing. They let browsers find each other on the same LAN and through most home routers.
- Some networks (strict company firewalls, some mobile carriers, symmetric NAT) block direct connections; then a **TURN relay** is needed. Run your own (e.g. `coturn`) or use a provider, then uncomment the TURN entry in `voice-config.js` and put in *your* `urls`, `username` and `credential`. No TURN credentials are included in this project – do not commit real ones to a public repository. Set `iceTransportPolicy: 'relay'` to test that TURN works.
- Audio between players is end-to-end between browsers (DTLS-SRTP encrypted); a TURN server only relays encrypted packets.

**Limitations / things to know**
- WebRTC exposes each player's network address (IP) to the other players in the room – normal for peer-to-peer voice.
- Mesh voice suits 2–4 players; it would not scale to large rooms.
- Remote players cannot be heard if their browser blocks autoplay until a tap: use the *Enable sound* button (any tap also works).
- Cross-network play (different Wi-Fi/mobile data) additionally needs the game server to be reachable from the internet (port forwarding/tunnel) and may need TURN.
- If the server restarts or the WebSocket drops, voice stops with the room (the room is gone too); rejoin and tap the mic again.

**Voice tests** (`voice-tests/`): real Chromium browsers + a fake microphone against the real server. See `voice-tests/README.txt`.

## Honest testing notes
Developed and tested on Linux with g++ 13: all six test suites pass (465 checks), the new suites also pass under AddressSanitizer/UBSan, and Chromium runs covered lobby, moves, the AI match, a 3-player match where one player leaves, forfeit win and the leaderboard with no JS errors.
The Windows MinGW build script and the Winsock code path (`#ifdef _WIN32`) were reviewed but **not executed in the Linux development environment**; please run `build_windows_mingw.bat` on your PC. The CMake file is optional and was also not run here.

### Voice chat testing notes
Tested on Linux with Chromium (Playwright), the real C++ server and Chromium's *fake microphone* (a generated beep):
- **Voice (plain HTTP, localhost):** connection setup, real audio packets and non-silent decoded audio in both directions, mute/unmute, 4-player mesh with all mics on, room isolation, leaving/closing tabs, denied permission with the game still playable, mic track release, AI matches unaffected. (This part ran with Chrome's local-IP hiding (mDNS) switched off.)
- **HTTPS:** a local CA + certificate (created with OpenSSL the way mkcert does) was first rejected by Chromium (`ERR_CERT_AUTHORITY_INVALID`), then trusted by importing the CA into the browser's trust store. Two players then opened `https://<non-loopback address of the test machine>:8443` through `tools/https-proxy.js`, joined one room, used `wss://` signaling, enabled the microphone (no flags that disable security or certificate checks) and heard each other (RTP bytes plus decoded sound); mute/unmute worked. Plain `http://<that address>` was correctly *not* a secure context and showed the HTTPS hint. This run did not use the local-IP-hiding workaround.

**Not tested** (please check on real devices): the Windows batch files (`setup_https.bat`, `start_https.bat`), mkcert itself, importing the CA on real Windows/macOS/Android/iOS devices, a second physical laptop on Wi-Fi (the second player ran in a separate browser profile on the same machine), a real microphone and speakers, Firefox/Safari, TURN, networks with client isolation, and play across different networks.
