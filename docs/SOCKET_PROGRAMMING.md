# Socket Programming in LudoVerse

## Layers
`Browser WebSocket API → WebSocket protocol (RFC 6455) → TCP → IP`. We wrote the WebSocket layer ourselves in
`network/WebSocketServer.cpp` on top of ordinary TCP sockets.

## TCP server steps (in `WebSocketServer::start/run`)
1. `socket(AF_INET, SOCK_STREAM, 0)` – create a TCP socket.
2. `bind` to `INADDR_ANY` + port (all network cards, so other PCs on the Wi-Fi can connect).
3. `listen` – wait for connections.
4. `accept` in a loop – each new client gets its own `std::thread` (`handleClientConnection`).
5. `recv`/`send` on that socket; `close` at the end. Windows needs `WSAStartup`/`closesocket` (handled with `#ifdef _WIN32`).

## HTTP → WebSocket handshake
The browser first sends an HTTP GET with `Upgrade: websocket` and a random `Sec-WebSocket-Key`. The server replies
`101 Switching Protocols` with `Sec-WebSocket-Accept = Base64(SHA1(key + "258EAFA5-E914-47DA-95CA-C5AB0DC85B11"))`.
After that the same TCP connection carries WebSocket **frames**. (Unit-tested with the RFC's own example key.)
If the request is a normal GET (no Upgrade) the same server returns the website files from `client/`.

## Frames
Header: FIN+opcode byte, then mask bit + length (7 bits, or 16/64-bit extended), client→server payloads are XOR-masked
with a 4-byte key. Opcodes used: `1` text (our JSON), `8` close, `9/10` ping/pong. Limits: 64 KB per message.
`WebSocketProtocol::readFrame` returns `NEED_MORE_BYTES` for half-received frames because TCP is a stream, not a list of messages.

## Safety measures
Message size limits, JSON depth limit, `playerId/roomCode` verified against the connection, path-traversal blocked in
the file server (`..`), names sanitised, and the frontend writes text with `textContent` (no HTML injection).
`SIGPIPE` is ignored so writing to a closed socket cannot crash the server.

## Why WebSocket and TCP?
TCP is reliable and ordered – a dice result or move must never be lost or reordered. WebSocket keeps one connection
open so the **server can push** updates instantly (HTTP polling would be slow and wasteful). UDP is faster but
unreliable, and browsers cannot use raw UDP/TCP sockets anyway.

## The tick thread (AI)
Besides one thread per client, `run()` starts one helper thread, `runAiTimerLoop()`. Every 100 ms it takes the same mutex as the
client threads and calls `GameManager::onTick`, which lets AI players roll/move after their thinking delay. Only this helper
thread sleeps, so no client or room is ever blocked, and it stops when the server stops.
