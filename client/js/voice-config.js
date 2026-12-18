// voice-config.js - ICE (STUN / TURN) settings for voice chat. Edit this file, then reload the page.
//
// STUN lets two browsers discover their public address so they can connect directly
// (works on the same Wi-Fi/LAN and on most home networks).
// TURN is a relay server that is only needed when a direct connection is impossible
// (strict corporate firewalls, some mobile networks / symmetric NAT). TURN servers need
// credentials. Do NOT commit real credentials to a public repository: put your own values
// here only on the machine that runs the server (see README, "Voice chat").
window.LUDOVERSE_VOICE_CONFIG = {
  iceServers: [
    { urls: 'stun:stun.l.google.com:19302' },
    { urls: 'stun:stun1.l.google.com:19302' }
    // ---- optional TURN relay (remove the // to enable and fill in YOUR server) ----
    // , { urls: ['turn:turn.example.com:3478?transport=udp', 'turn:turn.example.com:3478?transport=tcp'],
    //     username: 'YOUR_TURN_USERNAME', credential: 'YOUR_TURN_PASSWORD' }
  ],
  // 'all' = try direct first, relay if needed (default). 'relay' = force TURN only (for testing TURN).
  iceTransportPolicy: 'all',
  // Port of the HTTPS front door (start_https.bat). Only used in messages that tell players where to open the game.
  httpsPort: 8443
};
