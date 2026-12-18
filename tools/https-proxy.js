// https-proxy.js - HTTPS (TLS) front door for the LudoVerse server. No npm packages needed.
//
// Why: browsers only allow the microphone on https:// pages (or localhost). The C++ server speaks plain
// HTTP/WebSocket, so this tiny program accepts HTTPS/WSS from the browsers and forwards everything,
// unchanged, to the C++ server on this same PC. The game itself is not modified.
//
//   browser --https/wss (encrypted)--> https-proxy.js --http/ws (this PC only)--> ludoverse_server.exe
//
// Usage:  node tools/https-proxy.js [--cert certs/server.pem] [--key certs/server-key.pem]
//                                   [--listen 8443] [--target 8080] [--target-host 127.0.0.1]
// The certificate and key are YOUR files, created on your PC with certs/make_certs.bat (mkcert).
// They are never part of the project and must not be shared or committed (certs/ is git-ignored).
'use strict';
const fs = require('fs');
const http = require('http');
const https = require('https');
const net = require('net');
const path = require('path');

function arg(name, fallback) {
  const i = process.argv.indexOf('--' + name);
  return i > 0 && process.argv[i + 1] ? process.argv[i + 1] : fallback;
}
const root = path.join(__dirname, '..');
const certFile = arg('cert', path.join(root, 'certs', 'server.pem'));
const keyFile = arg('key', path.join(root, 'certs', 'server-key.pem'));
const listenPort = parseInt(arg('listen', '8443'), 10);
const targetPort = parseInt(arg('target', '8080'), 10);
const targetHost = arg('target-host', '127.0.0.1');

let tlsOptions;
try {
  tlsOptions = { cert: fs.readFileSync(certFile), key: fs.readFileSync(keyFile), minVersion: 'TLSv1.2' };
} catch (e) {
  console.error('Could not read the certificate files:\n  ' + certFile + '\n  ' + keyFile +
                '\nCreate them first: run certs\\make_certs.bat (see README, "Voice chat over HTTPS").');
  process.exit(1);
}

// ---- normal page requests (index.html, css, js) ----
const server = https.createServer(tlsOptions, function (req, res) {
  const upstream = http.request({ host: targetHost, port: targetPort, method: req.method, path: req.url, headers: req.headers },
    function (up) { res.writeHead(up.statusCode, up.headers); up.pipe(res); });
  upstream.on('error', function () {
    if (!res.headersSent) res.writeHead(502, { 'Content-Type': 'text/plain' });
    res.end('LudoVerse server is not running on port ' + targetPort + '.');
  });
  req.pipe(upstream);
});

// ---- WebSocket (wss://) : forward the upgrade request and then copy bytes both ways ----
server.on('upgrade', function (req, clientSocket, head) {
  const upstream = net.connect(targetPort, targetHost, function () {
    let raw = req.method + ' ' + req.url + ' HTTP/' + req.httpVersion + '\r\n';
    for (let i = 0; i < req.rawHeaders.length; i += 2) raw += req.rawHeaders[i] + ': ' + req.rawHeaders[i + 1] + '\r\n';
    upstream.write(raw + '\r\n');
    if (head && head.length) upstream.write(head);
    upstream.pipe(clientSocket);
    clientSocket.pipe(upstream);
  });
  const close = function () { upstream.destroy(); clientSocket.destroy(); };
  upstream.on('error', close);
  clientSocket.on('error', close);
  upstream.on('close', function () { clientSocket.destroy(); });
  clientSocket.on('close', function () { upstream.destroy(); });
});

server.on('tlsClientError', function () { /* a browser that does not trust the certificate yet: ignore quietly */ });
server.on('error', function (e) {
  console.error(e.code === 'EADDRINUSE' ? 'Port ' + listenPort + ' is already in use.' : String(e));
  process.exit(1);
});

server.listen(listenPort, '0.0.0.0', function () {
  console.log('HTTPS proxy is up: https://localhost:' + listenPort + '  ->  http://' + targetHost + ':' + targetPort);
  const nets = require('os').networkInterfaces();
  Object.keys(nets).forEach(function (n) {
    nets[n].forEach(function (a) {
      if (a.family === 'IPv4' && !a.internal) console.log('  Other laptops open:  https://' + a.address + ':' + listenPort);
    });
  });
});
