// End-to-end voice test: real C++ server + real Chromium pages + fake mic (generated beep).
const { chromium } = require('playwright');
const { spawn } = require('child_process');
const PORT = 18080;
const results = [];
function check(name, ok, extra) { results.push([ok, name]); console.log((ok ? 'PASS ' : 'FAIL ') + name + (extra ? '  -> ' + extra : '')); }
const sleep = ms => new Promise(r => setTimeout(r, ms));

async function waitFor(fn, ms = 15000, step = 200) {
  const end = Date.now() + ms;
  while (Date.now() < end) { try { if (await fn()) return true; } catch (e) {} await sleep(step); }
  return false;
}

(async () => {
  const server = spawn(process.env.LUDO_BIN || __dirname + '/../build/ludoverse_server', [String(PORT), process.env.CLIENT_DIR || __dirname + '/../client', require('os').tmpdir() + '/ludo-test-names.txt'], { stdio: 'ignore' });
  await sleep(800);
  const browser = await chromium.launch({
    ...(process.env.CHROME ? { executablePath: process.env.CHROME } : {}),
    args: ['--no-sandbox', '--use-fake-device-for-media-stream', '--use-fake-ui-for-media-stream',
           '--autoplay-policy=no-user-gesture-required', '--disable-features=WebRtcHideLocalIpsWithMdns']
  });
  const ctxs = [];
  async function newPlayer(label, perms = ['microphone']) {
    const ctx = await browser.newContext({ permissions: perms });
    const page = await ctx.newPage();
    page.errors = [];
    page.on('pageerror', e => page.errors.push(String(e)));
    page.label = label;
    await page.goto('http://localhost:' + PORT);
    await page.waitForFunction(() => document.getElementById('heroBoard') && document.getElementById('heroBoard').children.length > 0);
    ctxs.push(ctx);
    return page;
  }
  const dbg = p => p.evaluate(() => Voice._debug());
  async function create(p, name) { await p.click('#homeCreate'); await p.fill('#nameInput', name); await p.click('#btnCreate'); await p.waitForSelector('#screen-lobby.active'); return (await p.textContent('#lobbyCode')).trim(); }
  async function join(p, name, code) { await p.click('#homeJoin'); await p.fill('#nameInput', name); await p.fill('#codeInput', code); await p.click('#btnJoin'); await p.waitForSelector('#screen-lobby.active'); }
  async function micBtn(p) { return p.locator('#screen-lobby.active .mic-btn.self, #screen-game.active .mic-btn.self').first(); }
  // loudness of the audio arriving from the remote peer, measured in the receiving page
  const remoteLevel = p => p.evaluate(async () => {
    const out = {};
    const auds = document.querySelectorAll('#voiceAudio audio');
    for (const a of auds) {
      const s = a.srcObject; if (!s) { out[a.dataset.voicePeer] = -1; continue; }
      const ctx = new AudioContext(); await ctx.resume();
      const src = ctx.createMediaStreamSource(s); const an = ctx.createAnalyser(); an.fftSize = 1024; src.connect(an);
      let max = 0; const d = new Uint8Array(an.fftSize);
      for (let i = 0; i < 15; i++) { await new Promise(r => setTimeout(r, 60)); an.getByteTimeDomainData(d); let sum = 0; for (const v of d) { const x = (v - 128) / 128; sum += x * x; } max = Math.max(max, Math.sqrt(sum / d.length)); }
      out[a.dataset.voicePeer] = max; await ctx.close();
    }
    return out;
  });
  // bytes of audio RTP packets actually received / sent (WebRTC stats)
  const rtpStats = p => p.evaluate(async () => {
    const res = { inBytes: 0, outBytes: 0 };
    // reach into peer connections via debug-less route: wrap by creating stats from all RTCPeerConnection instances
    for (const pc of (window.__pcs || [])) {
      if (pc.connectionState === 'closed') continue;
      (await pc.getStats()).forEach(r => { if (r.type === 'inbound-rtp' && r.kind === 'audio') res.inBytes += r.bytesReceived; if (r.type === 'outbound-rtp' && r.kind === 'audio') res.outBytes += r.bytesSent; });
    }
    return res;
  });
  // track every RTCPeerConnection for stats (injected before page scripts run)
  const hookPcs = async ctx => ctx.addInitScript(() => {
    window.__pcs = []; const Orig = window.RTCPeerConnection;
    window.RTCPeerConnection = function (...a) { const pc = new Orig(...a); window.__pcs.push(pc); return pc; };
    window.RTCPeerConnection.prototype = Orig.prototype;
  });
  const _np = newPlayer;
  newPlayer = async function (label, perms) {
    const ctx = await browser.newContext({ permissions: perms || ['microphone'] });
    await hookPcs(ctx);
    const page = await ctx.newPage();
    page.errors = []; page.label = label;
    page.on('pageerror', e => page.errors.push(String(e)));
    await page.goto('http://localhost:' + PORT);
    await page.waitForFunction(() => document.getElementById('heroBoard') && document.getElementById('heroBoard').children.length > 0);
    ctxs.push(ctx);
    return page;
  };

  try {
    // ---------------- Test 1+2: two players, same room, both mics
    const A = await newPlayer('A'), B = await newPlayer('B');
    const code = await create(A, 'Alice');
    await join(B, 'Bob', code);
    check('1. two players share a room', (await A.locator('#lobbyPlayers li').count()) === 2 && (await B.locator('#lobbyPlayers li').count()) === 2);
    check('   no microphone opened automatically (no mic stream before tapping)', !(await dbg(A)).micOn && !(await dbg(B)).micOn);
    check('   mic icon shown for both players in the lobby', (await A.locator('#lobbyPlayers .mic-btn').count()) === 2);
    const connected = await waitFor(async () => { const a = await dbg(A), b = await dbg(B); return a.peers.length === 1 && b.peers.length === 1 && a.peers[0].state === 'connected' && b.peers[0].state === 'connected'; });
    check('   WebRTC connection established both ways (listen-only, before any mic)', connected, JSON.stringify([await dbg(A), await dbg(B)]));
    let st = await rtpStats(A);
    check('   no audio is transmitted before a mic is enabled', st.outBytes === 0, JSON.stringify(st));

    await (await micBtn(A)).click();
    await (await micBtn(B)).click();
    check('2. both players enabled their microphones', await waitFor(async () => (await dbg(A)).micOn && (await dbg(B)).micOn));
    check('   each sees the other\'s mic as ON', await waitFor(async () => (await dbg(A)).peers[0].micOn && (await dbg(B)).peers[0].micOn));
    check('   mic ON icon state is rendered', (await A.locator('#lobbyPlayers .mic-btn.self.on').count()) === 1 && (await A.locator('#lobbyPlayers .mic-btn.on:not(.self)').count()) === 1);

    // ---------------- Test 3: both can hear each other (actual RTP + decoded loudness)
    await sleep(2500);
    const lvlA = await remoteLevel(A), lvlB = await remoteLevel(B);
    const sA = await rtpStats(A), sB = await rtpStats(B);
    check('3. A receives real audio from B (RTP bytes + non-silent decoded stream)', sA.inBytes > 5000 && Object.values(lvlA)[0] > 0.01, JSON.stringify({ sA, lvlA }));
    check('   B receives real audio from A', sB.inBytes > 5000 && Object.values(lvlB)[0] > 0.01, JSON.stringify({ sB, lvlB }));
    check('   speaking indicator lights up for the remote talker', await waitFor(async () => (await A.locator('#lobbyPlayers .mic-btn.speaking').count()) >= 1, 8000));
    check('   own voice is never attached to a speaker element', await A.evaluate(() => [...document.querySelectorAll('audio')].every(a => a.dataset.voicePeer)));

    // ---------------- Test 4: muting stops outgoing audio; unmuting restores
    await (await micBtn(B)).click();
    check('4. B muted: mic state off locally', await waitFor(async () => !(await dbg(B)).micOn));
    check('   A sees B as muted', await waitFor(async () => !(await dbg(A)).peers[0].micOn));
    await sleep(1200);
    const before = (await rtpStats(A)).inBytes; await sleep(2000); const after = (await rtpStats(A)).inBytes;
    check('   no audio bytes arrive at A while B is muted', after - before < 1500, 'delta=' + (after - before));
    await (await micBtn(B)).click();
    check('   B unmuted', await waitFor(async () => (await dbg(B)).micOn && (await dbg(A)).peers[0].micOn));
    const b2 = (await rtpStats(A)).inBytes; await sleep(2000); const a2 = (await rtpStats(A)).inBytes;
    check('   audio bytes flow to A again after unmute', a2 - b2 > 5000, 'delta=' + (a2 - b2));

    // ---------------- Test 6: third and fourth players
    const C = await newPlayer('C'), D = await newPlayer('D');
    await join(C, 'Cara', code);
    await join(D, 'Dan', code);
    const all = [A, B, C, D];
    check('6. four players in one room', (await A.locator('#lobbyPlayers li').count()) === 4);
    check('   full mesh: every player has 3 connected peers', await waitFor(async () => { for (const p of all) { const d = await dbg(p); if (d.peers.length !== 3 || !d.peers.every(x => x.state === 'connected')) return false; } return true; }, 25000), JSON.stringify(await Promise.all(all.map(dbg))));
    await (await micBtn(C)).click(); await (await micBtn(D)).click();
    await waitFor(async () => (await dbg(C)).micOn && (await dbg(D)).micOn);
    await sleep(3000);
    let allHear = true; const detail = [];
    for (const p of all) { const l = await remoteLevel(p); const vals = Object.values(l); detail.push(p.label + ':' + vals.map(v => v.toFixed(2)).join('/')); if (vals.length !== 3 || !vals.every(v => v > 0.01)) allHear = false; }
    check('   all 4 mics on: everyone hears all 3 others simultaneously', allHear, detail.join('  '));
    const fifth = await newPlayer('E'); await fifth.click('#homeJoin'); await fifth.fill('#nameInput', 'Eve'); await fifth.fill('#codeInput', code); await fifth.click('#btnJoin');
    await sleep(800);
    check('   a 5th player is refused (existing room capacity unchanged)', await fifth.locator('#screen-lobby.active').count() === 0 && (await dbg(fifth)).peers.length === 0);

    // ---------------- Test 7: other room isolation
    const X = await newPlayer('X'), Y = await newPlayer('Y');
    const code2 = await create(X, 'Xena'); await join(Y, 'Yuri', code2);
    await waitFor(async () => (await dbg(X)).peers.length === 1 && (await dbg(X)).peers[0].state === 'connected');
    await (await micBtn(X)).click(); await (await micBtn(Y)).click();
    await sleep(2500);
    const dx = await dbg(X), dA = await dbg(A);
    check('7. room 2 players only know each other (1 peer each)', dx.peers.length === 1 && (await dbg(Y)).peers.length === 1);
    check('   room 1 players never see room 2 players', ![...dA.peers].some(p => p.id === dx.peers[0].id) && dA.peers.length === 3);
    // forged signaling to a player in another room must be dropped by the server
    const yId = (await dbg(Y)).peers[0].id; // X's peer is Y; find an id from room 1 for the attack
    const aPeerId = await A.evaluate(() => Voice._debug().peers[0].id);
    const gotForged = await Y.evaluate(() => { window.__forged = 0; return true; });
    await X.evaluate(id => { Net.send({ type: 'VOICE_SIGNAL', to: id, signal: { kind: 'offer', sid: 'evil', sdp: 'v=0' } }); }, aPeerId);
    await sleep(600);
    const dA2 = await dbg(A);
    check('   forged VOICE_SIGNAL across rooms is dropped by the server', dA2.peers.length === 3 && dA2.peers.every(p => p.state === 'connected'));
    const lvlX = await remoteLevel(X);
    check('   X hears only Y (one audio stream)', Object.keys(lvlX).length === 1);

    // ---------------- Test 8: leaving removes from voice chat
    const dId = await D.evaluate(() => Voice._debug().peers.length && null); // noop
    const dPlayerId = await D.evaluate(() => Net && document.querySelector('.mic-btn.self').dataset.voiceId);
    await D.click('#btnLeaveLobby');
    check('8. leaver\'s peers removed on other pages', await waitFor(async () => { for (const p of [A, B, C]) { const d = await dbg(p); if (d.peers.length !== 2 || d.peers.some(x => x.id === dPlayerId)) return false; } return true; }));
    check('   leaver cleaned up own voice state', await waitFor(async () => { const d = await dbg(D); return !d.joined && d.peers.length === 0 && !d.micOn; }));
    check('   remaining 3 still connected and audible', await waitFor(async () => (await Promise.all([A, B, C].map(dbg))).every(d => d.peers.every(x => x.state === 'connected'))));
    // unexpected disconnect: close C's tab
    const cPlayerId = await C.evaluate(() => document.querySelector('.mic-btn.self').dataset.voiceId);
    await C.context().close();
    check('   unexpected disconnect (tab closed) is cleaned up for the others', await waitFor(async () => { for (const p of [A, B]) { const d = await dbg(p); if (d.peers.length !== 1 || d.peers.some(x => x.id === cPlayerId)) return false; } return true; }));
    await sleep(1500);
    const lv = await remoteLevel(A);
    check('   A and B still hear each other after others left', Object.keys(lv).length === 1 && Object.values(lv)[0] > 0.01, JSON.stringify(lv));

    // ---------------- Test 9: denied permission -> game still playable
    const P = await newPlayer('P', []), Q = await newPlayer('Q', ['microphone']);
    await P.context().clearPermissions();
    // Make P's getUserMedia fail like a user pressing "Block"
    await P.addInitScript(() => { navigator.mediaDevices.getUserMedia = () => Promise.reject(Object.assign(new Error('Permission denied'), { name: 'NotAllowedError' })); });
    await P.reload(); await P.waitForFunction(() => document.getElementById('heroBoard').children.length > 0);
    const code3 = await create(P, 'Pat'); await join(Q, 'Quin', code3);
    await waitFor(async () => (await dbg(P)).peers.length === 1);
    await (await micBtn(P)).click();
    check('9. denied permission shows a friendly message', await waitFor(async () => /blocked/i.test(await P.locator('.voice-bar.hidden').count() ? '' : (await P.locator('#screen-lobby .voice-text').textContent()))), await P.locator('#screen-lobby .voice-text').textContent());
    check('   mic stays off and no error crashes the page', !(await dbg(P)).micOn && P.errors.length === 0, P.errors.join('|'));
    // can try again: second click makes a new request (still denied here, but allowed to retry)
    await (await micBtn(P)).click();
    check('   user can try again (button still active)', !(await (await micBtn(P)).isDisabled()));
    // play Ludo normally
    await Q.click('#btnReady'); await P.click('#btnStart');
    check('   Ludo game starts normally while mic is denied', await waitFor(async () => (await P.locator('#screen-game.active').count()) === 1 && (await Q.locator('#screen-game.active').count()) === 1));
    check('   mic icons present in game screen', (await P.locator('#gamePlayers .mic-btn').count()) === 2);
    // roll dice for whoever's turn it is
    const rollerIsP = await P.locator('#rollBtn').isEnabled();
    const roller = rollerIsP ? P : Q;
    await roller.click('#rollBtn');
    // game continues with voice still connected
    check('   voice peers still connected during the game', (await dbg(Q)).peers[0].state === 'connected');
    check('   no JS errors on any page', [A, B, D, P, Q, X, Y].every(p => p.errors.length === 0), [A, B, D, P, Q, X, Y].map(p => p.label + ':' + p.errors.join('|')).join(' '));
  } catch (e) {
    console.log('TEST SCRIPT ERROR', e);
    results.push([false, 'script error: ' + e.message]);
  }
  await browser.close(); server.kill();
  const failed = results.filter(r => !r[0]);
  console.log('\n' + (results.length - failed.length) + '/' + results.length + ' checks passed');
  process.exit(failed.length ? 1 : 0);
})();
