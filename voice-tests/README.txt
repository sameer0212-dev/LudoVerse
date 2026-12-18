Voice chat end-to-end tests (real browsers, real server, fake microphone)
=========================================================================
They start the real server, open several Chromium pages and check: WebRTC connections, real audio
packets and loudness in both directions, mute/unmute, 4 players, room isolation, leaving, denied
permission, mic track release, AI match unaffected, message-size limits.

Setup (Linux/macOS, needs Node.js):
    npm install playwright && npx playwright install chromium
    cd server && g++ -std=c++17 -O1 -pthread -o ../build/ludoverse_server main.cpp network/WebSocketServer.cpp game/*.cpp dsa/NameTrie.cpp && cd ..
    cd voice-tests && node voice-e2e-rooms.js && node voice-e2e-lifecycle.js
Optional environment variables: LUDO_BIN (server binary), CLIENT_DIR, CHROME (browser executable).
The browsers are started with Chromium test flags (fake microphone, auto-allow prompt, no local-IP hiding).

HTTPS / LAN check (voice-e2e-https.js)
--------------------------------------
Start the server and tools/https-proxy.js (see README, "Voice chat over HTTPS"), make sure the machine running the
test trusts your certificate (mkcert -install), then:
    HTTPS_URL=https://192.168.1.25:8443 HTTP_LAN_URL=http://192.168.1.25:8080 node voice-e2e-https.js
It opens two players through the HTTPS address, checks secure context, wss://, microphone permission, audio in both
directions, mute/unmute, and that plain http://<LAN-IP> is NOT given microphone access. No certificate checks are disabled.

