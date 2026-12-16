// autocomplete.js - player-name suggestions while typing.
// The browser sends GET_NAME_SUGGESTIONS {prefix} over the WebSocket; the C++ server
// searches its Trie of saved names and answers NAME_SUGGESTIONS {prefix, names}.
//
// To keep requests low:
//  - we wait until the user stops typing for a moment (DEBOUNCE_MS),
//  - every answer is cached by prefix,
//  - if a shorter prefix already returned FEWER than the server's maximum, that list
//    already contains every possible match, so longer prefixes are filtered locally.
const NameAutocomplete = (function () {
  const DEBOUNCE_MS = 150;
  const SERVER_MAX_RESULTS = 8;          // must match GameManager::MAX_NAME_SUGGESTIONS
  const INPUT_IDS = ['nameInput', 'aiNameInput'];

  let cache = {};                        // lowercase prefix -> array of names
  let activeBox = null;                  // the name box the user is typing in
  let debounceTimer = null;

  function prefixOf(input) { return input.value.replace(/^\s+/, ''); }
  function cacheKey(prefix) { return prefix.toLowerCase(); }

  // Look for an answer we already have (exact prefix, or a complete shorter list).
  function findInCache(prefix) {
    const key = cacheKey(prefix);
    if (cache[key]) return cache[key];
    for (let length = key.length - 1; length >= 1; length--) {
      const shorter = cache[key.slice(0, length)];
      if (shorter && shorter.length < SERVER_MAX_RESULTS)
        return shorter.filter(function (name) { return name.toLowerCase().startsWith(key); });
    }
    return null;
  }

  function onType(box) {
    activeBox = box;
    clearTimeout(debounceTimer);
    const prefix = prefixOf(box.input);
    if (!prefix) { hide(box); return; }                    // empty input: no request
    const cached = findInCache(prefix);
    if (cached) { show(box, cached); return; }
    debounceTimer = setTimeout(function () {
      if (!Net.send({ type: 'GET_NAME_SUGGESTIONS', prefix: prefix })) hide(box);
    }, DEBOUNCE_MS);
  }

  // Answer from the server. It may be old (the user kept typing): then only cache it.
  function onSuggestions(message) {
    const prefix = String(message.prefix || '').replace(/^\s+/, '');
    if (!prefix) return;
    cache[cacheKey(prefix)] = Array.isArray(message.names) ? message.names : [];
    if (activeBox && document.activeElement === activeBox.input &&
        cacheKey(prefixOf(activeBox.input)) === cacheKey(prefix)) {
      show(activeBox, cache[cacheKey(prefix)]);
    }
  }

  function show(box, names) {
    const typed = prefixOf(box.input);
    // Nothing useful to show if the only match is exactly what is already typed.
    if (names.length === 0 || (names.length === 1 && names[0].toLowerCase() === typed.toLowerCase())) {
      hide(box); return;
    }
    box.names = names;
    box.highlighted = -1;
    box.list.textContent = '';
    names.forEach(function (name, index) {
      const item = document.createElement('li');
      item.setAttribute('role', 'option');
      item.id = box.list.id + '-' + index;
      item.dataset.index = index;
      const matched = document.createElement('strong');       // the part the user typed
      matched.textContent = name.slice(0, typed.length);
      item.appendChild(matched);
      item.appendChild(document.createTextNode(name.slice(typed.length)));
      box.list.appendChild(item);
    });
    box.list.classList.remove('hidden');
    box.input.setAttribute('aria-expanded', 'true');
  }

  function hide(box) {
    box.list.classList.add('hidden');
    box.list.textContent = '';
    box.names = [];
    box.highlighted = -1;
    box.input.setAttribute('aria-expanded', 'false');
    box.input.removeAttribute('aria-activedescendant');
  }

  function highlight(box, index) {
    const items = box.list.children;
    if (items.length === 0) return;
    box.highlighted = (index + items.length) % items.length;  // wrap around
    for (let i = 0; i < items.length; i++) items[i].classList.toggle('active', i === box.highlighted);
    box.input.setAttribute('aria-activedescendant', items[box.highlighted].id);
  }

  function choose(box, index) {
    const name = box.names[index];
    if (name === undefined) return;
    box.input.value = name;
    hide(box);
    box.input.focus();
  }

  function onKey(box, event) {
    const isOpen = !box.list.classList.contains('hidden');
    if (!isOpen) return;
    if (event.key === 'ArrowDown') { event.preventDefault(); highlight(box, box.highlighted + 1); }
    else if (event.key === 'ArrowUp') { event.preventDefault(); highlight(box, box.highlighted - 1); }
    else if (event.key === 'Escape') { hide(box); }
    else if (event.key === 'Enter' && box.highlighted >= 0) {
      // Enter picks the highlighted name instead of submitting the form
      event.preventDefault();
      event.stopImmediatePropagation();
      choose(box, box.highlighted);
    }
  }

  function attach(input) {
    const list = document.createElement('ul');
    list.id = input.id + 'Suggestions';
    list.className = 'suggestions hidden';
    list.setAttribute('role', 'listbox');
    input.parentNode.classList.add('has-suggestions');
    input.insertAdjacentElement('afterend', list);
    input.setAttribute('role', 'combobox');
    input.setAttribute('aria-autocomplete', 'list');
    input.setAttribute('aria-controls', list.id);
    input.setAttribute('aria-expanded', 'false');

    const box = { input: input, list: list, names: [], highlighted: -1 };
    input.addEventListener('input', function () { onType(box); });
    input.addEventListener('keydown', function (event) { onKey(box, event); });
    input.addEventListener('focus', function () { cache = {}; });   // names may have been added since
    input.addEventListener('blur', function () { hide(box); });
    // mousedown (not click) so the input does not lose focus before we read the choice
    list.addEventListener('mousedown', function (event) {
      const item = event.target.closest('li');
      if (!item) return;
      event.preventDefault();
      choose(box, parseInt(item.dataset.index, 10));
    });
  }

  Net.on('NAME_SUGGESTIONS', onSuggestions);
  // Attached now (before app.js runs) so our Enter key handler runs before app.js's.
  INPUT_IDS.forEach(function (id) {
    const input = document.getElementById(id);
    if (input) attach(input);
  });

  return { attach: attach };
})();
