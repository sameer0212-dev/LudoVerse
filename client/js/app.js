// app.js - wires buttons to messages and server messages to the screens.
(function () {
  const $ = UI.$;
  const S = { playerId: '', roomCode: '', board: null, lastState: null, overShown: false };

  function remember(name) { try { localStorage.setItem('ludoverse-name', name); } catch (e) {} }
  function recall() { try { return localStorage.getItem('ludoverse-name') || ''; } catch (e) { return ''; } }
  function playerName() { return $('nameInput').value.trim(); }
  function joinError(text) { $('joinError').textContent = text || ''; }

  function ctx() { return { type: '', roomCode: S.roomCode, playerId: S.playerId }; }
  function sendAction(type, extra) {
    const m = Object.assign({ roomCode: S.roomCode, playerId: S.playerId }, extra || {});
    m.type = type;
    if (!Net.send(m)) UI.toast('Not connected to the server.', true);
  }

  function goHome() { S.roomCode = ''; S.overShown = false; UI.show('home'); }

  function showJoin(focusId) {
    joinError('');
    document.querySelectorAll('.choice').forEach(function (c) { c.classList.remove('focus'); });
    if (focusId) $(focusId).classList.add('focus');
    $('serverField').classList.toggle('hidden', location.protocol !== 'file:');
    UI.show('join');
    (focusId === 'choiceJoin' ? $('codeInput') : $('nameInput')).focus();
  }

  function needName() {
    const n = playerName();
    if (!n) { joinError('Please enter your name first.'); $('nameInput').focus(); return null; }
    remember(n); joinError('');
    return n;
  }

  // ------------------------------------------------ server -> browser
  Net.onStatus(function (status) { UI.setConn(status); Voice.onConnection(status); });

  Net.on('CONNECTED', function (m) {
    S.playerId = m.playerId; S.board = m.board;
    Game.buildBoard(m.board);
    Game.setContext(ctx());
    // decorative board on the landing page: the real board with all tokens in their yards
    const hero = Board.create($('heroBoard'), m.board);
    Board.update(hero, [0, 1, 2, 3].map(function (s) {
      return { seat: s, tokens: m.board.yards[s].map(function (y, i) { return { id: i, row: y.row, col: y.col }; }) };
    }), {});
    UI.setConn('open');
  });

  Net.on('ROOM_JOINED', function (m) {
    S.roomCode = m.roomCode; S.overShown = false;
    Game.setContext({ roomCode: S.roomCode, playerId: S.playerId });
    $('queuePanel').classList.add('hidden');
    Voice.onRoomJoined(S.playerId, S.roomCode);   // voice chat follows the room (no microphone is opened here)
  });

  Net.on('GAME_STATE', function (st) {
    S.lastState = st;
    Voice.onState(st);
    Game.setContext({ roomCode: S.roomCode, playerId: S.playerId });
    if (st.status === 'LOBBY') { S.overShown = false; UI.renderLobby(st, S.playerId); UI.show('lobby'); }
    else if (st.status === 'PLAYING') { S.overShown = false; Game.renderState(st); if (UI.current() !== 'game') UI.show('game'); }
    else if (st.status === 'FINISHED') { Game.renderState(st); if (!S.overShown && UI.current() !== 'over') UI.show('game'); }
  });

  Net.on('DICE_RESULT', function (m) { Game.onDice(m); });

  Net.on('GAME_OVER', function (m) { S.overShown = true; Game.showOver(m, S.playerId); });

  Net.on('PLAYER_JOINED', function (m) { UI.toast(m.name + ' joined the room.'); });
  Net.on('PLAYER_LEFT', function (m) { UI.toast(m.name + ' left the room.'); });

  Net.on('LEFT_ROOM', function () { Voice.onRoomLeft(); goHome(); });

  Net.on('QUEUE_STATUS', function (m) {
    const panel = $('queuePanel');
    if (m.inQueue) {
      panel.classList.remove('hidden');
      $('queueText').textContent = 'In queue: position ' + m.position + ' of ' + m.size + '. Waiting for another player...';
    } else panel.classList.add('hidden');
  });

  Net.on('LEADERBOARD', function (m) { UI.renderLeaderboard(m.entries); });

  Net.on('ERROR', function (m) {
    if (UI.current() === 'ai') $('aiError').textContent = m.message;
    else if (UI.current() === 'join') joinError(m.message);
    else UI.toast(m.message, true);
  });

  // ------------------------------------------------ browser -> server
  $('brandHome').onclick = function () { if (!S.roomCode) goHome(); };
  $('homePlay').onclick = function () { showJoin('choiceQueue'); };
  $('homeCreate').onclick = function () { showJoin('choiceCreate'); };
  $('homeJoin').onclick = function () { showJoin('choiceJoin'); };
  $('homeBoard').onclick = function () { Net.send({ type: 'GET_LEADERBOARD' }); UI.show('board'); };
  $('joinBack').onclick = goHome;
  $('lbBack').onclick = function () { S.roomCode ? UI.show(S.overShown ? 'over' : 'lobby') : goHome(); };
  $('btnLbRefresh').onclick = function () { Net.send({ type: 'GET_LEADERBOARD' }); };
  $('btnOverBoard').onclick = function () { Net.send({ type: 'GET_LEADERBOARD' }); UI.show('board'); };

  // ---- Play with AI ----
  let aiCount = 1;
  $('homeAI').onclick = function () {
    $('aiError').textContent = '';
    $('aiNameInput').value = playerName() || recall();
    UI.show('ai');
    $('aiNameInput').focus();
  };
  $('aiBack').onclick = goHome;
  document.querySelectorAll('#aiCountSeg .seg-btn').forEach(function (b) {
    b.onclick = function () {
      aiCount = parseInt(b.dataset.count, 10);
      document.querySelectorAll('#aiCountSeg .seg-btn').forEach(function (o) { o.classList.toggle('active', o === b); });
    };
  });
  $('btnStartAI').onclick = function () {
    const n = $('aiNameInput').value.trim();
    if (!n) { $('aiError').textContent = 'Please enter your name first.'; $('aiNameInput').focus(); return; }
    remember(n); $('nameInput').value = n; $('aiError').textContent = '';
    Net.send({ type: 'CREATE_AI_ROOM', name: n, aiCount: aiCount });
  };
  $('aiNameInput').onkeydown = function (e) { if (e.key === 'Enter') $('btnStartAI').click(); };

  $('btnCreate').onclick = function () { const n = needName(); if (n) Net.send({ type: 'CREATE_ROOM', name: n }); };
  $('btnJoin').onclick = function () {
    const n = needName(); if (!n) return;
    const code = $('codeInput').value.trim().toUpperCase();
    if (code.length !== 4) { joinError('Room codes have 4 letters.'); return; }
    Net.send({ type: 'JOIN_ROOM', name: n, roomCode: code });
  };
  $('codeInput').onkeydown = function (e) { if (e.key === 'Enter') $('btnJoin').click(); };
  $('btnQueue').onclick = function () { const n = needName(); if (n) Net.send({ type: 'JOIN_QUEUE', name: n }); };
  $('btnLeaveQueue').onclick = function () { Net.send({ type: 'LEAVE_QUEUE' }); };

  $('btnCopy').onclick = function () {
    const code = $('lobbyCode').textContent;
    const done = function () { UI.toast('Room code ' + code + ' copied.'); };
    if (navigator.clipboard && window.isSecureContext) navigator.clipboard.writeText(code).then(done, function () { UI.toast('Code: ' + code); });
    else { const t = document.createElement('textarea'); t.value = code; document.body.appendChild(t); t.select();
           try { document.execCommand('copy'); done(); } catch (e) { UI.toast('Code: ' + code); } t.remove(); }
  };
  $('btnReady').onclick = function () {
    const me = S.lastState && S.lastState.players.find(function (p) { return p.id === S.playerId; });
    sendAction('PLAYER_READY', { ready: !(me && me.ready) });
  };
  $('btnStart').onclick = function () { sendAction('START_GAME'); };
  $('btnLeaveLobby').onclick = function () { sendAction('LEAVE_ROOM'); };

  $('rollBtn').onclick = function () { $('rollBtn').disabled = true; sendAction('ROLL_DICE'); };
  $('btnLeaveGame').onclick = function () { if (confirm('Leave this game? Your tokens stay on the board and you forfeit.')) sendAction('LEAVE_ROOM'); };

  $('btnAgain').onclick = function () { sendAction('PLAY_AGAIN'); };
  $('btnOverHome').onclick = function () { sendAction('LEAVE_ROOM'); };

  // ---- How to Play dialog ----
  const help = $('helpDialog');
  $('btnHelp').onclick = function () { if (help.showModal) help.showModal(); else help.setAttribute('open', ''); };
  $('btnHelpClose').onclick = function () { if (help.close) help.close(); else help.removeAttribute('open'); };
  help.addEventListener('click', function (e) { if (e.target === help) $('btnHelpClose').click(); });   // click on the backdrop

  // ------------------------------------------------ start
  $('nameInput').value = recall();
  $('serverField').classList.toggle('hidden', location.protocol !== 'file:');
  Game.setDie && Game.setDie(1);
  Net.connect();
})();
