// WebSocketServer.h - a small WebSocket (RFC 6455) server written on top of plain
// TCP sockets (Winsock on Windows, BSD sockets on Linux/macOS). No external library.
//
// How it works, step by step:
//  1. start()  opens a listening TCP socket on a port.
//  2. run()    waits for clients. Every new client gets its own thread.
//  3. Each client thread reads the first HTTP request:
//       - a normal page request  -> send a file from client/ (the website) and close,
//       - a WebSocket upgrade    -> do the handshake, then read WebSocket frames.
//  4. Every complete text message is given to GameManager, and the replies it
//     returns are sent to the right clients.
//
// Thread safety (two locks):
//  - gameManagerMutex:       only ONE thread may change the game at a time.
//  - connectedClientsMutex:  protects the list of connected clients AND every
//                            send on a WebSocket, so two threads can never mix
//                            their bytes on the same socket.
#ifndef LUDOVERSE_WEBSOCKETSERVER_H
#define LUDOVERSE_WEBSOCKETSERVER_H

#include <atomic>
#include <map>
#include <mutex>
#include <string>
#include <vector>
#include "../game/GameManager.h"

#ifdef _WIN32
  #include <winsock2.h>
  typedef SOCKET SocketHandle;        // Windows: a socket is a SOCKET
#else
  typedef int SocketHandle;           // Linux/macOS: a socket is an int
#endif

// ---- WebSocket protocol helpers (public so the test client can reuse them) ----
namespace WebSocketProtocol {
    // Frame types ("opcodes") defined by RFC 6455
    const int OPCODE_CONTINUATION = 0x0;   // next piece of a message split into parts
    const int OPCODE_TEXT = 0x1;           // our JSON messages
    const int OPCODE_BINARY = 0x2;         // not used by LudoVerse (ignored)
    const int OPCODE_CLOSE = 0x8;
    const int OPCODE_PING = 0x9;
    const int OPCODE_PONG = 0xA;

    const size_t MAX_MESSAGE_SIZE = 64 * 1024;   // bigger messages close the connection

    // One decoded WebSocket frame.
    struct WebSocketFrame {
        int opcode;
        bool isFinalPart;          // the "FIN" bit: true if this is the last part of the message
        std::string payload;       // the data, already unmasked
        WebSocketFrame() : opcode(0), isFinalPart(true) {}
    };

    // Result of trying to read one frame from the bytes received so far.
    enum FrameReadResult {
        FRAME_READY,               // one whole frame was read (and removed from the bytes)
        NEED_MORE_BYTES,           // the frame has not fully arrived yet
        FRAME_ERROR                // broken or too large: close the connection
    };

    std::string sha1Hash(const std::string& data);              // 20 raw bytes
    std::string base64Encode(const std::string& data);
    std::string createAcceptKey(const std::string& clientKey);  // value of Sec-WebSocket-Accept

    // buildFrame: server frames are NOT masked; client frames MUST be masked (used by tests).
    std::string buildFrame(int opcode, const std::string& payload, bool shouldMask);

    // readFrame: takes one frame from the front of receivedBytes.
    FrameReadResult readFrame(std::string& receivedBytes, WebSocketFrame& frame);
}

class WebSocketServer {
public:
    WebSocketServer(GameManager& gameManager, const std::string& websiteFolder);
    ~WebSocketServer();

    bool start(int portNumber);   // returns false if the port cannot be opened
    void run();                   // blocks: accepts clients until stop() is called
    void stop();
    int port() const { return listeningPort; }

private:
    GameManager& gameManager;
    std::string websiteFolder;                       // the client/ folder with index.html
    int listeningPort;
    SocketHandle listeningSocket;
    std::atomic<bool> isRunning;                     // read by many threads, so it is atomic

    std::mutex gameManagerMutex;                     // guards gameManager
    std::mutex connectedClientsMutex;                // guards connectedClients and socket sends
    std::map<int, SocketHandle> connectedClients;    // client id -> its WebSocket socket
    int nextClientId;                                // only used by the run() thread

    // ---- one thread per client ----
    void handleClientConnection(SocketHandle clientSocket, int clientId);
    bool receiveHttpRequest(SocketHandle clientSocket, std::string& httpRequest, std::string& extraBytes);
    bool sendHandshakeResponse(SocketHandle clientSocket, const std::string& httpRequest);
    void receiveMessagesUntilDisconnect(SocketHandle clientSocket, int clientId, std::string receivedBytes);
    bool handleFrame(int clientId, const WebSocketProtocol::WebSocketFrame& frame, std::string& textMessage);

    // ---- the list of connected clients, and sending to them ----
    void addConnectedClient(int clientId, SocketHandle clientSocket);
    bool removeConnectedClient(int clientId);
    void sendFrameToClient(int clientId, const std::string& webSocketFrame);
    void sendMessageToClient(int clientId, const std::string& messageText);
    void sendRepliesToClients(const std::vector<Outgoing>& replies);

    // ---- website files (normal HTTP) ----
    void serveWebsiteFile(SocketHandle clientSocket, const std::string& httpRequest);

    // ---- helper thread that lets AI players act (see GameManager::onTick) ----
    void runAiTimerLoop();
};

#endif
