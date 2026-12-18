// ui.js - screen switching, toasts, and the non-board screens (lobby, leaderboard).
const UI = (function () {
  const COLOR_VARS = ['var(--c0)', 'var(--c1)', 'var(--c2)', 'var(--c3)'];

  function $(id) { return document.getElementById(id); }

  // el(): create an element with text. We use textContent (never innerHTML) so a
  // player name like "<script>" can never run as code.
  function el(tag, className, text) {
    const e = document.createElement(tag);
    if (className) e.className = className;
    if (text !== undefined) e.textContent = text;
    return e;
  }

  function show(name) {
    document.querySelectorAll('.screen').forEach(function (s) { s.classList.remove('active'); });
    $('screen-' + name).classList.add('active');
    window.scrollTo(0, 0);
  }
  function current() {
    const a = document.querySelector('.screen.active');
    return a ? a.id.replace('screen-', '') : '';
  }

  function toast(text, bad) {
    const t = el('div', 'toast' + (bad ? ' bad' : ''), text);
    $('toasts').appendChild(t);
    setTimeout(function () { t.remove(); }, 3800);
  }

  // Connection state is tracked but no longer drawn on screen. Net.send() already
  // reports "Not connected" through a toast if the player acts while offline.
  let connState = 'connecting';
  function setConn(status) { connState = status; }
  function connection() { return connState; }

  function colorOf(seat) { return COLOR_VARS[seat] || 'var(--line)'; }

  function dot(seat) {
    const d = el('span', 'dot');
    d.style.setProperty('--dotc', colorOf(seat));
    return d;
  }

  // ---------------- lobby ----------------
  function renderLobby(state, myId) {
    $('lobbyCode').textContent = state.roomCode;
    $('shareUrl').textContent = location.protocol === 'file:' ? 'the server address' : location.origin;
    const list = $('lobbyPlayers');
    list.textContent = '';
    state.players.forEach(function (p) {
      const li = el('li');
      li.appendChild(dot(p.seat));
      li.appendChild(el('strong', '', p.name + (p.id === myId ? ' (you)' : '')));
      const tags = el('span', 'spacer');
      if (p.id === state.hostId) tags.appendChild(el('span', 'tag tag-host', 'host'));
      else tags.appendChild(el('span', 'tag' + (p.ready ? ' tag-ready' : ''), p.ready ? 'ready' : 'not ready'));
      const mic = (typeof Voice !== 'undefined') ? Voice.badge(p) : null;       // voice chat microphone icon (voice.js)
      if (mic) tags.appendChild(mic);
      li.appendChild(tags);
      list.appendChild(li);
    });
    const n = state.players.length;
    $('lobbyCount').textContent = n + ' / 4';
    $('lobbyWait').classList.toggle('hidden', n >= 2);

    const iAmHost = state.hostId === myId;
    const me = state.players.find(function (p) { return p.id === myId; });
    const others = state.players.filter(function (p) { return p.id !== state.hostId; });
    const allReady = others.every(function (p) { return p.ready; });
    $('btnReady').classList.toggle('hidden', iAmHost);
    $('btnReady').textContent = me && me.ready ? 'Not ready' : "I'm ready";
    $('btnStart').classList.toggle('hidden', !iAmHost);
    $('btnStart').disabled = !(n >= 2 && allReady);
    $('lobbyHint').textContent = iAmHost
      ? (n < 2 ? 'Share the code - you need at least 2 players.' : allReady ? 'Everyone is ready. Start when you like!' : 'Waiting for everyone to press "I\'m ready".')
      : 'The host starts the game once everyone is ready.';
  }

  // ---------------- tables ----------------
  function fillTable(tableId, rows) {
    const body = $(tableId).querySelector('tbody');
    body.textContent = '';
    rows.forEach(function (cols, i) {
      const tr = el('tr', i === 0 ? 'first' : '');
      cols.forEach(function (c) { tr.appendChild(el('td', '', String(c))); });
      body.appendChild(tr);
    });
  }

  function renderLeaderboard(entries) {
    fillTable('lbTable', entries.map(function (e) { return [e.rank, e.name, e.score, e.wins, e.games]; }));
    $('lbEmpty').classList.toggle('hidden', entries.length > 0);
    $('lbTable').classList.toggle('hidden', entries.length === 0);
  }

  return { $: $, el: el, show: show, current: current, toast: toast, setConn: setConn, connection: connection, dot: dot,
           colorOf: colorOf, renderLobby: renderLobby, fillTable: fillTable, renderLeaderboard: renderLeaderboard };
})();
