// main.cpp - starts LudoVerse: creates the GameManager, the WebSocket server, and runs.
// Usage:  ludoverse_server [port] [path-to-client-folder] [path-to-names-file]
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iostream>
#include "game/GameManager.h"
#include "network/WebSocketServer.h"

#ifdef _WIN32
  #include <winsock2.h>
  #include <ws2tcpip.h>
#else
  #include <arpa/inet.h>
  #include <netinet/in.h>
  #include <sys/socket.h>
  #include <unistd.h>
#endif

using namespace std;

// Find the client/ folder whether the program is started from the project root,
// from server/, or from a build folder.
static string findClientDir() {
    const char* candidates[] = {"client", "../client", "../../client", "../../../client", "../../../../client"};
    for (const char* c : candidates) {
        ifstream f(string(c) + "/index.html");
        if (f) return c;
    }
    return "client";
}

// Work out this PC's address on the local network (e.g. 192.168.1.23).
// Trick: "connect" a UDP socket to a public address. UDP connect sends nothing; it only
// makes the OS choose the network adapter it would really use, and getsockname() then
// tells us that adapter's IP. Returns "" if the PC has no network connection.
static string findLanAddress() {
    string result;
#ifdef _WIN32
    SOCKET s = socket(AF_INET, SOCK_DGRAM, 0);
    if (s == INVALID_SOCKET) return result;
#else
    int s = socket(AF_INET, SOCK_DGRAM, 0);
    if (s < 0) return result;
#endif
    sockaddr_in remote;
    memset(&remote, 0, sizeof(remote));
    remote.sin_family = AF_INET;
    remote.sin_port = htons(53);
    inet_pton(AF_INET, "8.8.8.8", &remote.sin_addr);
    if (connect(s, (sockaddr*)&remote, sizeof(remote)) == 0) {
        sockaddr_in local;
        socklen_t len = sizeof(local);
        if (getsockname(s, (sockaddr*)&local, &len) == 0) {
            char text[INET_ADDRSTRLEN] = {0};
            if (inet_ntop(AF_INET, &local.sin_addr, text, sizeof(text))) result = text;
        }
    }
#ifdef _WIN32
    closesocket(s);
#else
    close(s);
#endif
    if (result == "0.0.0.0" || result.rfind("127.", 0) == 0) result.clear();
    return result;
}

int main(int argc, char** argv) {
    int port = (argc > 1) ? atoi(argv[1]) : 8080;
    string clientDir = (argc > 2) ? argv[2] : findClientDir();
    // names.txt lives in the project folder (next to client/), so the same file is
    // used no matter which folder the server is started from.
    string namesFile = (argc > 3) ? argv[3] : clientDir + "/../names.txt";

    GameManager manager;
    int loadedNames = manager.loadSavedNames(namesFile);   // rebuild the Trie after a restart

    WebSocketServer server(manager, clientDir);
    if (!server.start(port)) {
        cerr << "Could not start the server on port " << port << " (is it already in use?)\n";
        return 1;
    }

    string lan = findLanAddress();
    cout << "\nLudoVerse is up on port " << port << ".\n\n"
         << "  On this PC:        http://localhost:" << port << "\n";
    if (!lan.empty())
        cout << "  On other devices:  http://" << lan << ":" << port << "   (same Wi-Fi / network)\n";
    else
        cout << "  On other devices:  no network found - connect to Wi-Fi and restart the server\n";
    cout << "  Voice chat: the microphone works on localhost; other devices need HTTPS (run start_https.bat, see README).\n";
    cout << "\n" << loadedNames << " saved player names loaded. Press Ctrl+C to stop.\n\n" << flush;

    server.run();
    return 0;
}