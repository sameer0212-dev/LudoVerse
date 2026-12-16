// socket.js - the browser side of the WebSocket connection to the C++ server.
// The browser's built-in WebSocket API runs over TCP; messages are JSON text.
const Net = (function () {
  let ws = null;
  let retryTimer = null;
  let manualClose = false;
  const handlers = {};            // message type -> function(msg)
  let statusFn = function () {};

  // The site is normally served BY the C++ server, so the WebSocket goes to the same host:port.
  // If index.html was opened directly from disk (file://) the address comes from the input box.
  function wsUrl() {
    if (location.protocol === 'file:') {
      const box = document.getElementById('serverInput');
      return 'ws://' + ((box && box.value.trim()) || 'localhost:8080');
    }
    return (location.protocol === 'https:' ? 'wss://' : 'ws://') + location.host;
  }

  function connect() {
    manualClose = false;
    clearTimeout(retryTimer);
    statusFn('connecting');
    try { ws = new WebSocket(wsUrl()); } catch (e) { statusFn('closed'); scheduleRetry(); return; }
    ws.onopen = function () { statusFn('open'); };
    ws.onclose = function () { statusFn('closed'); if (!manualClose) scheduleRetry(); };
    ws.onerror = function () { /* onclose follows */ };
    ws.onmessage = function (event) {
      let msg;
      try { msg = JSON.parse(event.data); } catch (e) { return; }
      const fn = handlers[msg.type];
      if (fn) fn(msg);
    };
  }

  function scheduleRetry() {
    clearTimeout(retryTimer);
    retryTimer = setTimeout(connect, 2000);
  }

  function send(obj) {
    if (!ws || ws.readyState !== WebSocket.OPEN) return false;
    ws.send(JSON.stringify(obj));
    return true;
  }

  return {
    connect: connect,
    send: send,
    on: function (type, fn) { handlers[type] = fn; },
    onStatus: function (fn) { statusFn = fn; },
    isOpen: function () { return ws && ws.readyState === WebSocket.OPEN; },
    reconnect: function () { manualClose = true; if (ws) ws.close(); connect(); }
  };
})();
