// HTTPS / LAN verification: two players open the game through the HTTPS address (e.g. https://192.168.1.25:8443),
// both enable the microphone and must hear each other over WSS + WebRTC.
// Prerequisite: server + tools/https-proxy.js are running, and the browser trusts your certificate
// (this test does NOT disable certificate checks).
//   HTTPS_URL=https://192.168.1.25:8443  [HTTP_LAN_URL=http://192.168.1.25:8080]  node voice-e2e-https.js
const { chromium } = require('playwright');
const HTTPS_URL = process.env.HTTPS_URL, HTTP_LAN_URL = process.env.HTTP_LAN_URL;
if (!HTTPS_URL) { console.log('Set HTTPS_URL, e.g. HTTPS_URL=https://192.168.1.25:8443'); process.exit(2); }
const results = [];
function check(n, ok, x) { results.push(ok); console.log((ok ? 'PASS ' : 'FAIL ') + n + (x ? '  -> ' + x : '')); }
const sleep = ms => new Promise(r => setTimeout(r, ms));
async function waitFor(fn, ms = 20000) { const e = Date.now() + ms; while (Date.now() < e) { try { if (await fn()) return true; } catch (x) {} await sleep(200); } return false; }
(async () => {
  const browser = await chromium.launch({
    ...(process.env.CHROME ? { executablePath: process.env.CHROME } : {}),
    // fake microphone + auto-allow prompt are TEST flags; there is deliberately no flag that ignores certificate errors
    args: ['--no-sandbox', '--use-fake-device-for-media-stream', '--use-fake-ui-for-media-stream', '--autoplay-policy=no-user-gesture-required']
  });
  async function player(label, url) {
    const ctx = await browser.newContext({ permissions: ['microphone'] });
    await ctx.addInitScript(() => {
      window.__pcs = []; const O = window.RTCPeerConnection;
      window.RTCPeerConnection = function (...a) { const pc = new O(...a); window.__pcs.push(pc); return pc; }; window.RTCPeerConnection.prototype = O.prototype;
      window.__ws = []; const W = window.WebSocket;
      window.WebSocket = function (...a) { window.__ws.push(a[0]); return new W(...a); }; window.WebSocket.prototype = W.prototype;
      Object.assign(window.WebSocket, { CONNECTING: 0, OPEN: 1, CLOSING: 2, CLOSED: 3 });
    });
    const p = await ctx.newPage(); p.errors = []; p.label = label; p.on('pageerror', e => p.errors.push(String(e)));
    await p.goto(url);
    await p.waitForFunction(() => document.getElementById('heroBoard') && document.getElementById('heroBoard').children.length > 0);
    return p;
  }
  const dbg = p => p.evaluate(() => Voice._debug());
  const self = p => p.locator('.screen.active .mic-btn.self').first();
  const rtp = p => p.evaluate(async () => { const r = { inBytes: 0, outBytes: 0 }; for (const pc of window.__pcs) { if (pc.connectionState === 'closed') continue; (await pc.getStats()).forEach(s => { if (s.type === 'inbound-rtp' && s.kind === 'audio') r.inBytes += s.bytesReceived; if (s.type === 'outbound-rtp' && s.kind === 'audio') r.outBytes += s.bytesSent; }); } return r; });
  const level = p => p.evaluate(async () => { const out = []; for (const a of document.querySelectorAll('#voiceAudio audio')) { const ctx = new AudioContext(); await ctx.resume(); const src = ctx.createMediaStreamSource(a.srcObject); const an = ctx.createAnalyser(); an.fftSize = 1024; src.connect(an); let max = 0; const d = new Uint8Array(an.fftSize); for (let i = 0; i < 15; i++) { await new Promise(r => setTimeout(r, 60)); an.getByteTimeDomainData(d); let s = 0; for (const v of d) { const x = (v - 128) / 128; s += x * x; } max = Math.max(max, Math.sqrt(s / d.length)); } out.push(max); await ctx.close(); } return out; });
  try {
    const host = await player('host', HTTPS_URL), second = await player('second', HTTPS_URL);
    for (const p of [host, second]) {
      check(p.label + ': page is a secure context (https, certificate accepted)', await p.evaluate(() => isSecureContext && location.protocol === 'https:'), await p.evaluate(() => location.origin));
      check('   microphone API is available', await p.evaluate(() => !!(navigator.mediaDevices && navigator.mediaDevices.getUserMedia)));
    }
    await host.click('#homeCreate'); await host.fill('#nameInput', 'Host'); await host.click('#btnCreate'); await host.waitForSelector('#screen-lobby.active');
    const code = (await host.textContent('#lobbyCode')).trim();
    await second.click('#homeJoin'); await second.fill('#nameInput', 'Guest'); await second.fill('#codeInput', code); await second.click('#btnJoin'); await second.waitForSelector('#screen-lobby.active');
    check('both players are in the same room', (await host.locator('#lobbyPlayers li').count()) === 2 && (await second.locator('#lobbyPlayers li').count()) === 2, 'room ' + code);
    const ws = await host.evaluate(() => window.__ws);
    check('signaling uses secure WebSocket (wss://)', ws.length > 0 && ws.every(u => u.startsWith('wss://')), JSON.stringify(ws));
    check('WebRTC connected both ways', await waitFor(async () => { const a = await dbg(host), b = await dbg(second); return a.peers.length === 1 && b.peers.length === 1 && a.peers[0].state === 'connected' && b.peers[0].state === 'connected'; }), JSON.stringify([await dbg(host), await dbg(second)]));
    await self(host).click(); await self(second).click();
    check('both players enabled their microphones (permission granted)', await waitFor(async () => (await dbg(host)).micOn && (await dbg(second)).micOn));
    await sleep(3000);
    const lh = await level(host), ls = await level(second), sh = await rtp(host), ss = await rtp(second);
    check('host hears guest (audio packets + non-silent sound)', sh.inBytes > 5000 && lh[0] > 0.01, JSON.stringify({ sh, lh }));
    check('guest hears host (audio packets + non-silent sound)', ss.inBytes > 5000 && ls[0] > 0.01, JSON.stringify({ ss, ls }));
    await self(second).click(); await waitFor(async () => !(await dbg(second)).micOn); await sleep(1200);
    const b0 = (await rtp(host)).inBytes; await sleep(2000); const b1 = (await rtp(host)).inBytes;
    check('muting the guest stops audio at the host', b1 - b0 < 1500, 'delta=' + (b1 - b0));
    await self(second).click(); await waitFor(async () => (await dbg(second)).micOn); await sleep(1000);
    const c0 = (await rtp(host)).inBytes; await sleep(2000);
    check('unmuting restores audio', (await rtp(host)).inBytes - c0 > 5000);
    if (HTTP_LAN_URL) {
      const plain = await player('plain-http-lan', HTTP_LAN_URL);
      await plain.click('#homeJoin'); await plain.fill('#nameInput', 'Plain'); await plain.fill('#codeInput', code); await plain.click('#btnJoin'); await plain.waitForSelector('#screen-lobby.active');
      const secure = await plain.evaluate(() => isSecureContext);
      await self(plain).click(); await sleep(500);
      const txt = await plain.locator('#screen-lobby .voice-text').textContent();
      check('plain http://<LAN-IP> is NOT a secure context and shows the HTTPS hint (security not bypassed)', secure === false && /https:\/\//.test(txt) && !(await dbg(plain)).micOn, txt);
    }
    check('no JS errors', [host, second].every(p => p.errors.length === 0), [host, second].map(p => p.errors.join('|')).join(' '));
  } catch (e) { console.log('SCRIPT ERROR', e); results.push(false); }
  await browser.close();
  console.log(results.filter(Boolean).length + '/' + results.length + ' passed'); process.exit(results.every(Boolean) ? 0 : 1);
})();
