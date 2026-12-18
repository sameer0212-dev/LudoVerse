// game.js - the game screen: board, dice, turn banner, players, history.
// It only SHOWS what the server says (GAME_STATE) and sends the player's clicks.
const Game = (function () {
  const $ = UI.$;
  const PIPS = { 1: [5], 2: [1, 9], 3: [1, 5, 9], 4: [1, 3, 7, 9], 5: [1, 3, 5, 7, 9], 6: [1, 3, 4, 6, 7, 9] };
  let board = null;
  let rolling = false;
  let ctx = { playerId: '', roomCode: '' };

  function setContext(c) { ctx = c; }

  function buildBoard(boardData) {
    board = Board.create($('boardHolder'), boardData);
  }

  function setDie(value) {
    const die = $('die');
    die.textContent = '';
    die.dataset.face = value;
    for (let i = 1; i <= 9; i++) {
      const pip = document.createElement('span');
      if ((PIPS[value] || []).indexOf(i) !== -1) pip.className = 'on';
      die.appendChild(pip);
    }
  }

  // DICE_RESULT arrived: shake the die for a moment, then show the real value.
  function onDice(msg) {
    const die = $('die');
    rolling = true;
    die.classList.remove('rolling'); void die.offsetWidth; die.classList.add('rolling');
    let ticks = 0;
    const timer = setInterval(function () {
      setDie(1 + Math.floor(Math.random() * 6));
      if (++ticks >= 6) {
        clearInterval(timer);
        setDie(msg.diceValue);
        die.classList.remove('rolling');
        rolling = false;
      }
    }, 80);
  }

  function renderState(state) {
    if (!board) return;
    const me = state.players.find(function (p) { return p.id === ctx.playerId; });
    const myTurn = state.status === 'PLAYING' && state.currentPlayer === ctx.playerId;
    const cur = state.players.find(function (p) { return p.id === state.currentPlayer; });

    const meta = $('gameMeta');
    if (meta) meta.textContent = state.roomCode ? 'Room ' + state.roomCode : 'Match';

    // turn banner
    const banner = $('turnBanner');
    banner.style.setProperty('--turnc', cur ? UI.colorOf(cur.seat) : 'var(--line)');
    if (state.status === 'FINISHED') banner.textContent = 'Game finished';
    else if (state.aiThinking) banner.textContent = (cur ? cur.name : 'Ludo AI') + ' is thinking...';
    else if (myTurn) banner.textContent = state.awaitingMove ? 'Your turn - pick a glowing token' : 'Your turn - roll the dice!';
    else banner.textContent = cur ? cur.name + "'s turn" : 'Waiting...';

    // dice + roll button
    if (!rolling && state.dice > 0) setDie(state.dice);
    else if (!rolling && !$('die').firstChild) setDie(1);
    $('rollBtn').disabled = !(myTurn && !state.awaitingMove);
    $('statusMsg').textContent = state.message || '';

    // board tokens (legal tokens are clickable only for me, only after my roll)
    Board.update(board, state.players, {
      mySeat: me ? me.seat : -1,
      legal: myTurn && state.awaitingMove ? state.legalTokens : [],
      onPick: function (tokenId) {
        Net.send({ type: 'MOVE_TOKEN', roomCode: ctx.roomCode, playerId: ctx.playerId, tokenId: tokenId });
      }
    });

    // players panel
    const list = $('gamePlayers');
    list.textContent = '';
    state.players.forEach(function (p) {
      const li = UI.el('li', (p.id === state.currentPlayer ? 'turn ' : '') + (p.connected ? '' : 'gone'));
      li.style.setProperty('--dotc', UI.colorOf(p.seat));
      li.appendChild(UI.dot(p.seat));
      li.appendChild(UI.el('span', '', p.name + (p.id === ctx.playerId ? ' (you)' : '') + (p.connected ? '' : ' - left')));
      if (p.isAI) li.appendChild(UI.el('span', 'tag tag-ai', 'AI'));
      const mic = (typeof Voice !== 'undefined') ? Voice.badge(p) : null;       // voice chat microphone icon (voice.js)
      if (mic) li.appendChild(mic);
      li.appendChild(UI.el('span', 'home', p.home + '/4 home'));
      list.appendChild(li);
    });

    // move history (server sends it newest first)
    const hist = $('historyList');
    hist.textContent = '';
    state.history.forEach(function (h) {
      const li = UI.el('li');
      li.appendChild(UI.dot(['red', 'green', 'yellow', 'blue'].indexOf(h.color)));
      const from = h.from === 0 ? 'yard' : h.from, to = h.to === 57 ? 'home' : h.to;
      let text = h.player + ': token ' + h.token + ' (rolled ' + h.dice + ') ' + from + ' to ' + to;
      if (h.captured > 0) text += ' - captured!';
      li.appendChild(UI.el('span', '', text));
      hist.appendChild(li);
    });
  }

  function showOver(msg, myId) {
    const winner = msg.rankings.find(function (r) { return r.id === msg.winner; });
    $('winnerTitle').textContent = winner ? (winner.id === myId ? 'You win!' : winner.name + ' wins!') : 'Game over';
    $('overMessage').textContent = msg.message || '';
    UI.fillTable('rankTable', msg.rankings.map(function (r) { return [r.rank, r.name + (r.id === myId ? ' (you)' : '') + (r.isAI ? ' [AI]' : ''), r.home + '/4', r.points]; }));
    UI.show('over');
  }

  return { setContext: setContext, buildBoard: buildBoard, renderState: renderState, onDice: onDice, showOver: showOver, setDie: setDie };
})();
