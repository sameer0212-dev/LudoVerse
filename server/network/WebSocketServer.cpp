#include "WebSocketServer.h"
#include <chrono>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <sstream>
#include <thread>

#ifdef _WIN32
  #include <ws2tcpip.h>
  const int SHUTDOWN_BOTH_DIRECTIONS = SD_BOTH;
#else
  #include <arpa/inet.h>
  #include <netinet/in.h>
  #include <netinet/tcp.h>
  #include <sys/socket.h>
  #include <csignal>
  #include <unistd.h>
  const SocketHandle INVALID_SOCKET = -1;
  const int SHUTDOWN_BOTH_DIRECTIONS = SHUT_RDWR;
#endif

using namespace std;

// =====================================================================
//  Small socket helpers (the only place where Windows and Linux differ)
// =====================================================================

static bool initializeSocketLibrary() {
#ifdef _WIN32
    WSADATA windowsSocketInfo;
    return WSAStartup(MAKEWORD(2, 2), &windowsSocketInfo) == 0;   // Windows needs this once
#else
    signal(SIGPIPE, SIG_IGN);   // writing to a closed socket must return an error, not kill the server
    return true;
#endif
}

static void closeSocket(SocketHandle socketToClose) {
#ifdef _WIN32
    closesocket(socketToClose);
#else
    close(socketToClose);
#endif
}

// send() may send only part of the data, so keep sending until everything is out.
static bool sendAllBytes(SocketHandle targetSocket, const string& data) {
    size_t bytesSent = 0;
    while (bytesSent < data.size()) {
        int sentNow = (int)send(targetSocket, data.data() + bytesSent, (int)(data.size() - bytesSent), 0);
        if (sentNow <= 0) return false;   // the connection is broken
        bytesSent += sentNow;
    }
    return true;
}

// Reads whatever bytes have arrived and appends them. Returns false if the client disconnected.
static bool receiveMoreBytes(SocketHandle clientSocket, string& receivedBytes) {
    char readBuffer[4096];
    int bytesRead = (int)recv(clientSocket, readBuffer, sizeof readBuffer, 0);
    if (bytesRead <= 0) return false;
    receivedBytes.append(readBuffer, bytesRead);
    return true;
}

static string toLowerCase(string text) {
    for (char& character : text) character = (char)tolower((unsigned char)character);
    return text;
}

// Returns the value of an HTTP header (the name is case-insensitive), or "" if it is missing.
// Example: for "Upgrade: websocket" getHeaderValue(request, "upgrade") returns "websocket".
static string getHeaderValue(const string& httpRequest, const string& headerName) {
    string lowerRequest = toLowerCase(httpRequest);
    string searchText = "\r\n" + toLowerCase(headerName) + ":";
    size_t headerStart = lowerRequest.find(searchText);
    if (headerStart == string::npos) return "";

    size_t valueStart = headerStart + searchText.size();
    size_t valueEnd = httpRequest.find("\r\n", valueStart);
    string value = httpRequest.substr(valueStart, valueEnd - valueStart);

    size_t firstCharacter = value.find_first_not_of(" \t");
    size_t lastCharacter = value.find_last_not_of(" \t");
    if (firstCharacter == string::npos) return "";
    return value.substr(firstCharacter, lastCharacter - firstCharacter + 1);
}

// =====================================================================
//  WebSocket protocol (RFC 6455): handshake key and frames
// =====================================================================
namespace WebSocketProtocol {

static uint32_t rotateLeft(uint32_t value, int bits) { return (value << bits) | (value >> (32 - bits)); }

// SHA-1 hash, needed only for the handshake key. Returns the 20-byte digest.
// The letters a, b, c, d, e are the five "working variables" from the SHA-1 standard.
string sha1Hash(const string& data) {
    uint32_t hashPart[5] = {0x67452301, 0xEFCDAB89, 0x98BADCFE, 0x10325476, 0xC3D2E1F0};

    // Padding: add bit "1", then zeros, then the original length in bits (8 bytes),
    // so that the total length is a multiple of 64 bytes.
    string paddedData = data;
    uint64_t lengthInBits = (uint64_t)data.size() * 8;
    paddedData += (char)0x80;
    while (paddedData.size() % 64 != 56) paddedData += (char)0;
    for (int byteIndex = 7; byteIndex >= 0; byteIndex--)
        paddedData += (char)((lengthInBits >> (byteIndex * 8)) & 0xFF);

    // Process the data in blocks of 64 bytes.
    for (size_t blockStart = 0; blockStart < paddedData.size(); blockStart += 64) {
        uint32_t words[80];
        for (int i = 0; i < 16; i++) {
            const unsigned char* bytes = (const unsigned char*)&paddedData[blockStart + i * 4];
            words[i] = ((uint32_t)bytes[0] << 24) | ((uint32_t)bytes[1] << 16) | ((uint32_t)bytes[2] << 8) | bytes[3];
        }
        for (int i = 16; i < 80; i++)
            words[i] = rotateLeft(words[i - 3] ^ words[i - 8] ^ words[i - 14] ^ words[i - 16], 1);

        uint32_t a = hashPart[0], b = hashPart[1], c = hashPart[2], d = hashPart[3], e = hashPart[4];
        for (int round = 0; round < 80; round++) {
            uint32_t mixed, constant;
            if (round < 20)      { mixed = (b & c) | (~b & d);          constant = 0x5A827999; }
            else if (round < 40) { mixed = b ^ c ^ d;                   constant = 0x6ED9EBA1; }
            else if (round < 60) { mixed = (b & c) | (b & d) | (c & d); constant = 0x8F1BBCDC; }
            else                 { mixed = b ^ c ^ d;                   constant = 0xCA62C1D6; }
            uint32_t newValue = rotateLeft(a, 5) + mixed + e + constant + words[round];
            e = d; d = c; c = rotateLeft(b, 30); b = a; a = newValue;
        }
        hashPart[0] += a; hashPart[1] += b; hashPart[2] += c; hashPart[3] += d; hashPart[4] += e;
    }

    string digest;
    for (int part = 0; part < 5; part++)
        for (int byteIndex = 3; byteIndex >= 0; byteIndex--)
            digest += (char)((hashPart[part] >> (byteIndex * 8)) & 0xFF);
    return digest;
}

// Base64: every 3 bytes (24 bits) become 4 characters of 6 bits each.
// If the last group has only 1 or 2 bytes, '=' fills the missing characters.
string base64Encode(const string& data) {
    static const char* alphabet = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    string encoded;
    for (size_t groupStart = 0; groupStart < data.size(); groupStart += 3) {
        size_t bytesInGroup = data.size() - groupStart;
        if (bytesInGroup > 3) bytesInGroup = 3;

        uint32_t group = (unsigned char)data[groupStart] << 16;
        if (bytesInGroup > 1) group |= (unsigned char)data[groupStart + 1] << 8;
        if (bytesInGroup > 2) group |= (unsigned char)data[groupStart + 2];

        encoded += alphabet[(group >> 18) & 63];
        encoded += alphabet[(group >> 12) & 63];
        encoded += (bytesInGroup > 1) ? alphabet[(group >> 6) & 63] : '=';
        encoded += (bytesInGroup > 2) ? alphabet[group & 63] : '=';
    }
    return encoded;
}

// The browser checks this value to be sure it is talking to a real WebSocket server.
string createAcceptKey(const string& clientKey) {
    const string WEBSOCKET_MAGIC_GUID = "258EAFA5-E914-47DA-95CA-C5AB0DC85B11";   // fixed by RFC 6455
    return base64Encode(sha1Hash(clientKey + WEBSOCKET_MAGIC_GUID));
}

// Frame layout:  [FIN + opcode] [MASK bit + length] [extended length?] [mask key?] [payload]
string buildFrame(int opcode, const string& payload, bool shouldMask) {
    string frame;
    frame += (char)(0x80 | (opcode & 0x0F));            // 0x80 = FIN bit: this frame is complete

    size_t payloadLength = payload.size();
    int maskBit = shouldMask ? 0x80 : 0;
    if (payloadLength < 126) {                          // short: length fits in 7 bits
        frame += (char)(maskBit | payloadLength);
    } else if (payloadLength <= 0xFFFF) {               // medium: 126 + 2-byte length
        frame += (char)(maskBit | 126);
        frame += (char)(payloadLength >> 8);
        frame += (char)(payloadLength & 0xFF);
    } else {                                            // long: 127 + 8-byte length
        frame += (char)(maskBit | 127);
        for (int byteIndex = 7; byteIndex >= 0; byteIndex--)
            frame += (char)(((uint64_t)payloadLength >> (byteIndex * 8)) & 0xFF);
    }

    if (shouldMask) {
        const unsigned char maskKey[4] = {0x12, 0x34, 0x56, 0x78};
        for (int i = 0; i < 4; i++) frame += (char)maskKey[i];
        for (size_t i = 0; i < payloadLength; i++) frame += (char)(payload[i] ^ maskKey[i % 4]);
    } else {
        frame += payload;
    }
    return frame;
}

// TCP is a stream of bytes, not a list of messages: a frame can arrive in pieces,
// or several frames can arrive together. So we only take a frame once ALL its bytes are here.
FrameReadResult readFrame(string& receivedBytes, WebSocketFrame& frame) {
    if (receivedBytes.size() < 2) return NEED_MORE_BYTES;
    unsigned char firstByte = receivedBytes[0];
    unsigned char secondByte = receivedBytes[1];

    frame.isFinalPart = (firstByte & 0x80) != 0;
    frame.opcode = firstByte & 0x0F;
    bool isMasked = (secondByte & 0x80) != 0;

    uint64_t payloadLength = secondByte & 0x7F;
    size_t headerLength = 2;
    if (payloadLength == 126) {                         // real length is in the next 2 bytes
        if (receivedBytes.size() < 4) return NEED_MORE_BYTES;
        payloadLength = ((unsigned char)receivedBytes[2] << 8) | (unsigned char)receivedBytes[3];
        headerLength = 4;
    } else if (payloadLength == 127) {                  // real length is in the next 8 bytes
        if (receivedBytes.size() < 10) return NEED_MORE_BYTES;
        payloadLength = 0;
        for (int i = 0; i < 8; i++) payloadLength = (payloadLength << 8) | (unsigned char)receivedBytes[2 + i];
        headerLength = 10;
    }
    if (payloadLength > MAX_MESSAGE_SIZE) return FRAME_ERROR;

    size_t maskKeyLength = isMasked ? 4 : 0;
    size_t totalFrameLength = headerLength + maskKeyLength + (size_t)payloadLength;
    if (receivedBytes.size() < totalFrameLength) return NEED_MORE_BYTES;

    // Client frames are masked: every payload byte was XOR-ed with one of the 4 key bytes.
    // XOR-ing again with the same key gives back the original text.
    frame.payload = receivedBytes.substr(headerLength + maskKeyLength, (size_t)payloadLength);
    if (isMasked) {
        const char* maskKey = &receivedBytes[headerLength];
        for (size_t i = 0; i < frame.payload.size(); i++) frame.payload[i] ^= maskKey[i % 4];
    }
    receivedBytes.erase(0, totalFrameLength);           // this frame is used up
    return FRAME_READY;
}

} // namespace WebSocketProtocol

using namespace WebSocketProtocol;

// =====================================================================
//  Starting and stopping the server
// =====================================================================

WebSocketServer::WebSocketServer(GameManager& manager, const string& folder)
    : gameManager(manager), websiteFolder(folder), listeningPort(0),
      listeningSocket(INVALID_SOCKET), isRunning(false), nextClientId(1) {}

WebSocketServer::~WebSocketServer() { stop(); }

bool WebSocketServer::start(int portNumber) {
    if (!initializeSocketLibrary()) return false;

    listeningSocket = socket(AF_INET, SOCK_STREAM, 0);   // SOCK_STREAM = TCP
    if (listeningSocket == INVALID_SOCKET) return false;

    int optionEnabled = 1;   // allow restarting the server at once on the same port
    setsockopt(listeningSocket, SOL_SOCKET, SO_REUSEADDR, (const char*)&optionEnabled, sizeof optionEnabled);

    sockaddr_in serverAddress;
    memset(&serverAddress, 0, sizeof serverAddress);
    serverAddress.sin_family = AF_INET;
    serverAddress.sin_addr.s_addr = htonl(INADDR_ANY);   // listen on every network card (Wi-Fi/LAN)
    serverAddress.sin_port = htons((unsigned short)portNumber);

    if (::bind(listeningSocket, (sockaddr*)&serverAddress, sizeof serverAddress) != 0 ||
        ::listen(listeningSocket, 32) != 0) {
        closeSocket(listeningSocket);
        return false;
    }

    if (portNumber == 0) {   // port 0 = "any free port" (used by the tests): ask which one we got
        sockaddr_in chosenAddress;
        socklen_t addressSize = sizeof chosenAddress;
        getsockname(listeningSocket, (sockaddr*)&chosenAddress, &addressSize);
        portNumber = ntohs(chosenAddress.sin_port);
    }
    listeningPort = portNumber;
    isRunning = true;
    return true;
}

void WebSocketServer::stop() {
    if (!isRunning.exchange(false)) return;   // already stopped

    // Wake up the thread waiting in accept(): Linux needs shutdown(), Windows needs close.
    shutdown(listeningSocket, SHUTDOWN_BOTH_DIRECTIONS);
    closeSocket(listeningSocket);

    // Wake up every client thread waiting in recv() the same way, then forget the clients.
    // Each thread finishes normally (GameManager hears about the disconnect), and because
    // its client is no longer in the list, it knows its socket is already closed.
    lock_guard<mutex> clientsLock(connectedClientsMutex);
    for (auto& client : connectedClients) {
        shutdown(client.second, SHUTDOWN_BOTH_DIRECTIONS);
        closeSocket(client.second);
    }
    connectedClients.clear();
}

void WebSocketServer::run() {
    thread aiTimerThread(&WebSocketServer::runAiTimerLoop, this);

    while (isRunning) {
        sockaddr_in clientAddress;
        socklen_t addressSize = sizeof clientAddress;
        SocketHandle clientSocket = ::accept(listeningSocket, (sockaddr*)&clientAddress, &addressSize);
        if (clientSocket == INVALID_SOCKET) continue;      // stop() was called, or a failed accept

        int noDelay = 1;   // send our small JSON messages immediately (no waiting to batch them)
        setsockopt(clientSocket, IPPROTO_TCP, TCP_NODELAY, (const char*)&noDelay, sizeof noDelay);

        int clientId = nextClientId++;
        thread(&WebSocketServer::handleClientConnection, this, clientSocket, clientId).detach();
    }
    aiTimerThread.join();
}

// Runs in its OWN thread. Every 100 ms it asks the GameManager to let AI players act.
// Sleeping here only pauses this helper thread: clients and other rooms are never blocked.
void WebSocketServer::runAiTimerLoop() {
    while (isRunning) {
        this_thread::sleep_for(chrono::milliseconds(100));
        if (!isRunning) break;
        long long currentTimeMs = chrono::duration_cast<chrono::milliseconds>(
                                      chrono::steady_clock::now().time_since_epoch()).count();
        lock_guard<mutex> gameLock(gameManagerMutex);   // same lock as every client message
        sendRepliesToClients(gameManager.onTick(currentTimeMs));
    }
}

// =====================================================================
//  One client (runs in its own thread)
// =====================================================================

void WebSocketServer::handleClientConnection(SocketHandle clientSocket, int clientId) {
    // 1) Read the HTTP request that every browser connection starts with.
    string httpRequest, extraBytes;
    if (!receiveHttpRequest(clientSocket, httpRequest, extraBytes)) {
        closeSocket(clientSocket);
        return;
    }

    // 2) A normal page request (index.html, css, js): send the file and close.
    bool isWebSocketRequest = toLowerCase(getHeaderValue(httpRequest, "Upgrade")) == "websocket";
    if (!isWebSocketRequest) {
        serveWebsiteFile(clientSocket, httpRequest);
        closeSocket(clientSocket);
        return;
    }

    // 3) WebSocket: answer the handshake, then this connection carries frames.
    if (!sendHandshakeResponse(clientSocket, httpRequest)) {
        closeSocket(clientSocket);
        return;
    }
    addConnectedClient(clientId, clientSocket);
    {
        lock_guard<mutex> gameLock(gameManagerMutex);
        sendRepliesToClients(gameManager.onConnect(clientId));
    }

    // 4) Read messages until the client leaves (or the server stops).
    receiveMessagesUntilDisconnect(clientSocket, clientId, extraBytes);

    // 5) Clean up: tell the game (other players see PLAYER_LEFT), forget the client, close.
    {
        lock_guard<mutex> gameLock(gameManagerMutex);
        sendRepliesToClients(gameManager.onDisconnect(clientId));
    }
    bool socketStillOpen = removeConnectedClient(clientId);   // false if stop() already closed it
    if (socketStillOpen) {
        sendAllBytes(clientSocket, buildFrame(OPCODE_CLOSE, "", false));   // polite goodbye (may fail if already gone)
        closeSocket(clientSocket);
    }
}

// Reads until the empty line "\r\n\r\n" that ends the HTTP headers.
// Bytes after that line (rare: an early WebSocket frame) are returned in extraBytes.
bool WebSocketServer::receiveHttpRequest(SocketHandle clientSocket, string& httpRequest, string& extraBytes) {
    const size_t MAX_REQUEST_SIZE = 16384;
    string receivedBytes;
    size_t headerEnd;
    while ((headerEnd = receivedBytes.find("\r\n\r\n")) == string::npos) {
        if (receivedBytes.size() > MAX_REQUEST_SIZE) return false;
        if (!receiveMoreBytes(clientSocket, receivedBytes)) return false;
    }
    httpRequest = receivedBytes.substr(0, headerEnd + 4);
    extraBytes = receivedBytes.substr(headerEnd + 4);
    return true;
}

bool WebSocketServer::sendHandshakeResponse(SocketHandle clientSocket, const string& httpRequest) {
    string clientKey = getHeaderValue(httpRequest, "Sec-WebSocket-Key");
    if (clientKey.empty()) {
        sendAllBytes(clientSocket, "HTTP/1.1 400 Bad Request\r\nContent-Length: 0\r\nConnection: close\r\n\r\n");
        return false;
    }
    string handshakeResponse =
        "HTTP/1.1 101 Switching Protocols\r\n"
        "Upgrade: websocket\r\n"
        "Connection: Upgrade\r\n"
        "Sec-WebSocket-Accept: " + createAcceptKey(clientKey) + "\r\n\r\n";
    return sendAllBytes(clientSocket, handshakeResponse);
}

void WebSocketServer::receiveMessagesUntilDisconnect(SocketHandle clientSocket, int clientId, string receivedBytes) {
    string textMessage;   // a text message can arrive split over several frames
    while (isRunning) {
        WebSocketFrame frame;
        FrameReadResult result = readFrame(receivedBytes, frame);

        if (result == FRAME_ERROR) return;
        if (result == NEED_MORE_BYTES) {
            if (!receiveMoreBytes(clientSocket, receivedBytes)) return;   // client disconnected
            continue;
        }
        bool keepConnectionOpen = handleFrame(clientId, frame, textMessage);
        if (!keepConnectionOpen) return;
    }
}

// Reacts to one frame. Returns false when the connection should be closed.
bool WebSocketServer::handleFrame(int clientId, const WebSocketFrame& frame, string& textMessage) {
    switch (frame.opcode) {
        case OPCODE_CLOSE:
            return false;

        case OPCODE_PING:     // the client checks if we are alive: answer with the same data
            sendFrameToClient(clientId, buildFrame(OPCODE_PONG, frame.payload, false));
            return true;

        case OPCODE_TEXT:
        case OPCODE_CONTINUATION:
            textMessage += frame.payload;
            if (textMessage.size() > MAX_MESSAGE_SIZE) return false;
            if (frame.isFinalPart) {   // the whole message has arrived: give it to the game
                lock_guard<mutex> gameLock(gameManagerMutex);   // ONE client changes the game at a time
                sendRepliesToClients(gameManager.onMessage(clientId, textMessage));
                textMessage.clear();
            }
            return true;

        default:              // OPCODE_PONG and OPCODE_BINARY are not used by LudoVerse
            return true;
    }
}

// =====================================================================
//  Sending messages and the list of connected clients
// =====================================================================

void WebSocketServer::addConnectedClient(int clientId, SocketHandle clientSocket) {
    lock_guard<mutex> clientsLock(connectedClientsMutex);
    connectedClients[clientId] = clientSocket;
}

// Returns true if the client was still in the list (so its socket is still open).
bool WebSocketServer::removeConnectedClient(int clientId) {
    lock_guard<mutex> clientsLock(connectedClientsMutex);
    return connectedClients.erase(clientId) > 0;
}

// The lock is held while sending, so a client can never be removed (and its socket
// closed) in the middle of a send, and two sends never mix on the same socket.
void WebSocketServer::sendFrameToClient(int clientId, const string& webSocketFrame) {
    lock_guard<mutex> clientsLock(connectedClientsMutex);
    auto clientEntry = connectedClients.find(clientId);
    if (clientEntry == connectedClients.end()) return;   // client already left
    // If sending fails the client is disconnecting; its own thread will clean up.
    sendAllBytes(clientEntry->second, webSocketFrame);
}

void WebSocketServer::sendMessageToClient(int clientId, const string& messageText) {
    sendFrameToClient(clientId, buildFrame(OPCODE_TEXT, messageText, false));
}

void WebSocketServer::sendRepliesToClients(const vector<Outgoing>& replies) {
    for (const Outgoing& reply : replies) sendMessageToClient(reply.connId, reply.text);
}

// =====================================================================
//  Tiny static file server (the website in client/)
// =====================================================================

static string getContentType(const string& filePath) {
    size_t dotPosition = filePath.rfind('.');
    string extension = (dotPosition == string::npos) ? "" : toLowerCase(filePath.substr(dotPosition));
    if (extension == ".html") return "text/html; charset=utf-8";
    if (extension == ".css") return "text/css; charset=utf-8";
    if (extension == ".js") return "application/javascript; charset=utf-8";
    if (extension == ".svg") return "image/svg+xml";
    if (extension == ".png") return "image/png";
    if (extension == ".ico") return "image/x-icon";
    return "application/octet-stream";
}

static void sendHttpResponse(SocketHandle clientSocket, const string& requestMethod, const string& status,
                             const string& contentType, const string& body) {
    string header = "HTTP/1.1 " + status + "\r\n"
                    "Content-Type: " + contentType + "\r\n"
                    "Content-Length: " + to_string(body.size()) + "\r\n"
                    "Cache-Control: no-cache\r\n"
                    "Connection: close\r\n\r\n";
    bool isHeadRequest = (requestMethod == "HEAD");   // HEAD = headers only, no body
    sendAllBytes(clientSocket, isHeadRequest ? header : header + body);
}

void WebSocketServer::serveWebsiteFile(SocketHandle clientSocket, const string& httpRequest) {
    // First line looks like: "GET /css/style.css HTTP/1.1"
    istringstream firstLine(httpRequest.substr(0, httpRequest.find("\r\n")));
    string requestMethod, requestedPath, httpVersion;
    firstLine >> requestMethod >> requestedPath >> httpVersion;

    if (requestMethod != "GET" && requestMethod != "HEAD") {
        sendHttpResponse(clientSocket, requestMethod, "405 Method Not Allowed", "text/plain", "Method not allowed");
        return;
    }
    size_t queryStart = requestedPath.find('?');           // ignore "?v=2" style query strings
    if (queryStart != string::npos) requestedPath = requestedPath.substr(0, queryStart);
    if (requestedPath == "/") requestedPath = "/index.html";

    // Security: never allow ".." or backslashes, so nobody can read files outside client/.
    if (requestedPath.find("..") != string::npos || requestedPath.find('\\') != string::npos) {
        sendHttpResponse(clientSocket, requestMethod, "403 Forbidden", "text/plain", "Forbidden");
        return;
    }

    ifstream requestedFile(websiteFolder + requestedPath, ios::binary);
    if (!requestedFile) {
        sendHttpResponse(clientSocket, requestMethod, "404 Not Found", "text/plain", "Not found");
        return;
    }
    stringstream fileContents;
    fileContents << requestedFile.rdbuf();
    sendHttpResponse(clientSocket, requestMethod, "200 OK", getContentType(requestedPath), fileContents.str());
}
