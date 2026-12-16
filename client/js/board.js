// board.js - draws the Ludo board and the tokens.
// The browser does NOT know any rules: it draws the 15x15 grid the server sent
// (BoardArray on the server) and puts each token at the row/col the server gave it.
const Board = (function () {
  // cell codes (same numbers as BoardArray.h on the server)
  const TRACK = 1, SAFE = 2, HOME_PATH = 10, YARD_OUTER = 20, YARD_INNER = 25, CENTER = 30, START = 40;

  // Offsets (in % of a token's size) used when several tokens share one cell.
  const SPREAD = {
    1: [[0, 0]],
    2: [[-32, 0], [32, 0]],
    3: [[-32, -26], [32, -26], [0, 32]],
    4: [[-32, -32], [32, -32], [-32, 32], [32, 32]]
  };

  function create(holder, data) {
    holder.textContent = '';
    const root = document.createElement('div');
    root.className = 'board';
    const grid = document.createElement('div');
    grid.className = 'grid';

    for (let r = 0; r < data.size; r++) {
      for (let c = 0; c < data.size; c++) {
        const code = data.grid[r][c];
        const cell = document.createElement('div');
        cell.className = 'cell ' + cellClass(code);
        grid.appendChild(cell);
      }
    }
    root.appendChild(grid);

    const art = document.createElement('div');                  // coloured triangles in the centre
    art.className = 'center-art';
    for (let s = 0; s < 4; s++) { const t = document.createElement('div'); t.className = 't' + s; art.appendChild(t); }
    root.appendChild(art);

    for (let s = 0; s < 4; s++) {                               // circles marking the 4 yard slots
      for (let t = 0; t < 4; t++) {
        const slot = document.createElement('div');
        slot.className = 'slot';
        place(slot, data.yards[s][t].row, data.yards[s][t].col, data.size);
        root.appendChild(slot);
      }
    }
    holder.appendChild(root);
    return { root: root, size: data.size, tokens: {} };
  }

  function cellClass(code) {
    if (code === TRACK) return 'track';
    if (code === SAFE) return 'safe';
    if (code >= START && code < START + 4) return 'start s' + (code - START);
    if (code >= HOME_PATH && code < HOME_PATH + 4) return 'path s' + (code - HOME_PATH);
    if (code >= YARD_OUTER && code < YARD_OUTER + 4) return 'yard-outer s' + (code - YARD_OUTER);
    if (code >= YARD_INNER && code < YARD_INNER + 4) return 'yard-inner s' + (code - YARD_INNER);
    if (code === CENTER) return 'center-cell';
    return 'blank';
  }

  function place(el, row, col, size) {
    el.style.left = ((col + 0.5) / size * 100) + '%';
    el.style.top = ((row + 0.5) / size * 100) + '%';
  }

  // update: move/create tokens. players = [{seat, tokens:[{id,row,col}]}]
  // opts.legal = array of token ids that can be clicked (my tokens only)
  // opts.mySeat = my colour; opts.onPick(tokenId) = click handler
  function update(board, players, opts) {
    opts = opts || {};
    const legal = opts.legal || [];
    const seen = {};
    const groups = {};                                          // "row,col" -> list of keys

    players.forEach(function (p) {
      p.tokens.forEach(function (t) {
        const key = p.seat + '-' + t.id;
        seen[key] = true;
        let el = board.tokens[key];
        if (!el) {
          el = document.createElement('button');
          el.className = 'token s' + p.seat;
          el.textContent = String(t.id + 1);
          el.setAttribute('aria-label', 'Token ' + (t.id + 1));
          board.root.appendChild(el);
          board.tokens[key] = el;
        }
        el.dataset.seat = p.seat; el.dataset.id = t.id;
        place(el, t.row, t.col, board.size);
        const g = t.row + ',' + t.col;
        (groups[g] = groups[g] || []).push(el);
        const isLegal = opts.mySeat === p.seat && legal.indexOf(t.id) !== -1;
        el.classList.toggle('legal', isLegal);
        el.disabled = !isLegal;
        el.onclick = isLegal && opts.onPick ? function () { opts.onPick(t.id); } : null;
      });
    });

    Object.keys(groups).forEach(function (g) {                  // spread tokens sharing a cell
      const list = groups[g];
      const offs = SPREAD[Math.min(list.length, 4)];
      list.forEach(function (el, i) {
        const o = offs[i % offs.length];
        el.style.setProperty('--dx', o[0] + '%');
        el.style.setProperty('--dy', o[1] + '%');
      });
    });

    Object.keys(board.tokens).forEach(function (key) {          // remove tokens of players who left
      if (!seen[key]) { board.tokens[key].remove(); delete board.tokens[key]; }
    });
  }

  return { create: create, update: update };
})();
