const { chromium } = require('playwright');
const { spawn } = require('child_process');
const PORT = 18081; const results = [];
function check(n, ok, x) { results.push(ok); console.log((ok ? 'PASS ' : 'FAIL ') + n + (x ? '  -> ' + x : '')); }
const sleep = ms => new Promise(r => setTimeout(r, ms));
async function waitFor(fn, ms = 15000) { const e = Date.now() + ms; while (Date.now() < e) { try { if (await fn()) return true; } catch (x) {} await sleep(200); } return false; }
(async () => {
  const server = spawn(process.env.LUDO_BIN || __dirname + '/../build/ludoverse_server', [String(PORT), process.env.CLIENT_DIR || __dirname + '/../client', require('os').tmpdir() + '/ludo-test-names2.txt'], { stdio: 'ignore' });
  await sleep(800);
  const browser = await chromium.launch({ ...(process.env.CHROME ? { executablePath: process.env.CHROME } : {}),
    args: ['--no-sandbox', '--use-fake-device-for-media-stream', '--use-fake-ui-for-media-stream', '--autoplay-policy=no-user-gesture-required', '--disable-features=WebRtcHideLocalIpsWithMdns'] });
  async function player(label, viewport) {
    const ctx = await browser.newContext({ permissions: ['microphone'], viewport: viewport || { width: 1280, height: 800 } });
    await ctx.addInitScript(() => {   // record every getUserMedia track so we can inspect it
      window.__tracks = []; const g = navigator.mediaDevices.getUserMedia.bind(navigator.mediaDevices);
      navigator.mediaDevices.getUserMedia = async c => { const s = await g(c); s.getTracks().forEach(t => window.__tracks.push(t)); return s; };
    });
    const p = await ctx.newPage(); p.errors = []; p.label = label; p.on('pageerror', e => p.errors.push(String(e)));
    await p.goto('http://localhost:' + PORT);
    await p.waitForFunction(() => document.getElementById('heroBoard').children.length > 0);
    return p;
  }
  const dbg = p => p.evaluate(() => Voice._debug());
  const create = async (p, n) => { await p.click('#homeCreate'); await p.fill('#nameInput', n); await p.click('#btnCreate'); await p.waitForSelector('#screen-lobby.active'); return (await p.textContent('#lobbyCode')).trim(); };
  const join = async (p, n, c) => { await p.click('#homeJoin'); await p.fill('#nameInput', n); await p.fill('#codeInput', c); await p.click('#btnJoin'); await p.waitForSelector('#screen-lobby.active'); };
  const self = p => p.locator('.screen.active .mic-btn.self').first();
  const tracks = p => p.evaluate(() => window.__tracks.map(t => t.readyState));
  try {
    const A = await player('A'), B = await player('B');
    const code = await create(A, 'Alice'); await join(B, 'Bob', code);
    await waitFor(async () => (await dbg(A)).peers[0]?.state === 'connected');
    await self(A).click(); await waitFor(async () => (await dbg(A)).micOn);
    check('mic track is live while on', (await tracks(A)).join() === 'live');
    await self(A).click(); await waitFor(async () => !(await dbg(A)).micOn);
    check('mic track is STOPPED (readyState ended) after muting', (await tracks(A)).join() === 'ended');
    await self(A).click(); await waitFor(async () => (await dbg(A)).micOn);
    check('unmute opens a fresh live track', (await tracks(A)).join() === 'ended,live');

    // revoked / unplugged mic while talking (browser fires "ended" on the track)
    await A.evaluate(() => { const t = window.__tracks[1]; t.stop(); t.dispatchEvent(new Event('ended')); });
    check('mic that ends unexpectedly is switched off with a message', await waitFor(async () => { const d = await dbg(A); return !d.micOn && /disconnected|permission/i.test(d.micError); }));
    check('   room-mate sees it as muted', await waitFor(async () => !(await dbg(B)).peers[0].micOn));
    await self(A).click();
    check('   player can turn the mic on again afterwards', await waitFor(async () => (await dbg(A)).micOn && (await dbg(A)).micError === ''));

    // mute someone only for me
    await self(B).click(); await waitFor(async () => (await dbg(A)).peers[0].micOn);
    await A.locator('.screen.active .mic-btn:not(.self)').first().click();
    const d = await dbg(A);
    check('local "mute for me" silences that peer only on my side', d.peers[0].muted && await A.evaluate(() => document.querySelector('#voiceAudio audio').muted) && !(await dbg(B)).peers[0].muted);
    await A.locator('.screen.active .mic-btn:not(.self)').first().click();

    // leave and join a different room: voice follows the new room
    await A.click('#btnLeaveLobby'); await A.waitForSelector('#screen-home.active');
    check('leaving the room switches the mic off and clears voice state', await waitFor(async () => { const x = await dbg(A); return !x.joined && !x.micOn && x.peers.length === 0; }));
    check('   all A\'s mic tracks are ended after leaving', (await tracks(A)).every(s => s === 'ended'));
    check('   B no longer lists A', await waitFor(async () => (await dbg(B)).peers.length === 0));
    const C = await player('C'); const code2 = await create(C, 'Cleo');
    await join(A, 'Alice', code2);
    check('   A can join another room and voice connects there', await waitFor(async () => { const x = await dbg(A), c = await dbg(C); return x.roomCode === code2 && x.peers.length === 1 && x.peers[0].state === 'connected' && c.peers.length === 1 && c.peers[0].state === 'connected'; }));
    check('   B (old room) stays isolated from the new room', (await dbg(B)).peers.length === 0);

    // AI match: no voice UI, nothing connects, game works
    const E = await player('E');
    await E.click('#homeAI'); await E.fill('#aiNameInput', 'Solo'); await E.click('#btnStartAI'); await E.waitForSelector('#screen-game.active');
    await sleep(500);
    check('AI match: no microphone icons or voice bar are shown', (await E.locator('.mic-btn').count()) === 0 && (await E.locator('.voice-bar:not(.hidden)').count()) === 0);
    await E.waitForFunction(() => !document.getElementById('rollBtn').disabled, null, { timeout: 20000 });
    await E.click('#rollBtn');
    check('   AI match: dice roll still works', await waitFor(async () => (await E.locator('#historyList li').count()) > 0 || /rolled|moved|turn|six|no legal/i.test(await E.locator('#statusMsg').textContent()), 8000), await E.locator('#statusMsg').textContent());

    // protocol limits via raw WebSocket
    const lim = await E.evaluate(() => new Promise(res => {
      const ws = new WebSocket('ws://' + location.host); const out = { gameBig: '', voiceBig: '', bad: '' };
      ws.onmessage = ev => { const m = JSON.parse(ev.data);
        if (m.type === 'CONNECTED') { ws.send(JSON.stringify({ type: 'PING', pad: 'x'.repeat(5000) })); }
        else if (m.type === 'ERROR' && !out.gameBig) { out.gameBig = m.message; ws.send(JSON.stringify({ type: 'VOICE_SIGNAL', to: 'P1', signal: { kind: 'offer', sdp: 'x'.repeat(9000) } })); setTimeout(() => ws.send(JSON.stringify({ type: 'VOICE_JOIN' })), 200); }
        else if (m.type === 'ERROR') { out.voiceJoin = m.message; res(out); } };
      setTimeout(() => res(out), 4000); }));
    check('gameplay messages above 4096 bytes are still rejected', /too large/i.test(lim.gameBig), JSON.stringify(lim));
    check('9 KB voice signal is accepted by the size check (no "too large" error)', !/too large/i.test(lim.voiceJoin || '') && /room/i.test(lim.voiceJoin || ''), JSON.stringify(lim));

    // screenshots (desktop lobby with voice, game, mobile)
    const F = await player('F'); const code3 = await create(F, 'Faye'); const G = await player('G', { width: 390, height: 780 });
    await join(G, 'Gus', code3); await waitFor(async () => (await dbg(F)).peers[0]?.state === 'connected');
    await self(F).click(); await self(G).click(); await sleep(2500);
    await F.screenshot({ path: require('os').tmpdir() + '/ludo_lobby_desktop.png' });
    await G.screenshot({ path: require('os').tmpdir() + '/ludo_lobby_mobile.png' });
    await G.click('#btnReady'); await F.click('#btnStart'); await F.waitForSelector('#screen-game.active'); await G.waitForSelector('#screen-game.active'); await sleep(1500);
    await F.screenshot({ path: require('os').tmpdir() + '/ludo_game_desktop.png' });
    await G.evaluate(() => window.scrollTo(0, 99999)); await G.locator('#gamePlayers').scrollIntoViewIfNeeded(); await G.screenshot({ path: require('os').tmpdir() + '/ludo_game_mobile.png' });
    check('no JS errors on any page', [A, B, C, E, F, G].every(p => p.errors.length === 0), [A, B, C, E, F, G].map(p => p.errors.join('|')).join(' '));
  } catch (e) { console.log('SCRIPT ERROR', e); results.push(false); }
  await browser.close(); server.kill();
  console.log(results.filter(Boolean).length + '/' + results.length + ' passed'); process.exit(results.every(Boolean) ? 0 : 1);
})();
