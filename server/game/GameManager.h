// GameManager.h - the "brain" between the network and the game rooms.
// The network layer gives it raw text; it returns a list of messages to send.
// Because it never touches sockets it can be tested without any network.
//   ClientLinkedList -> every connected client
//   IntQueue         -> matchmaking line (FIFO)
//   MaxHeap          -> leaderboard
//   NameTrie         -> saved player names for autocomplete (names.txt)
#ifndef LUDOVERSE_GAMEMANAGER_H
#define LUDOVERSE_GAMEMANAGER_H
#include <map>
#include <random>
#include <string>
#include <vector>
#include "GameRoom.h"
#include "../dsa/ClientLinkedList.h"
#include "../dsa/IntQueue.h"
#include "../dsa/MaxHeap.h"
#include "../dsa/NameTrie.h"
#include "../voice/VoiceRegistry.h"
#include "../protocol/MessageHandler.h"

struct Outgoing {
    int connId;
    std::string text;
};

class GameManager {
public:
    static const int AI_DELAY_MS = 900;   // "thinking time" before the AI rolls / moves
    static const int MAX_NAME_SUGGESTIONS = 8;

    GameManager();
    ~GameManager();

    // loadSavedNames: called once at start-up. Puts every name from the file into the
    // Trie and remembers the file so that new names are appended to it.
    // Returns how many names were loaded (0 if the file does not exist yet).
    int loadSavedNames(const std::string& filePath);
    const NameTrie& savedNames() const { return playerNames; }

    std::vector<Outgoing> onConnect(int connId);
    std::vector<Outgoing> onMessage(int connId, const std::string& text);
    std::vector<Outgoing> onDisconnect(int connId);
    // onTick: called by the server about every 100 ms. It lets AI players act once their
    // thinking delay is over. It never sleeps, so other rooms and clients are never blocked.
    std::vector<Outgoing> onTick(long long nowMs);

    int clientCount() const { return clients.size(); }
    int roomCount() const { return (int)rooms.size(); }
    int queueLength() const { return matchQueue.size(); }
    GameRoom* findRoom(const std::string& code) const;
    const MaxHeap& board() const { return leaderboard; }
    int aiFailures() const { return aiFailureCount; }   // AI moves the server refused (must stay 0)
    int voiceMemberCount() const { return voice.size(); }   // players currently in a voice chat

private:
    ClientLinkedList clients;
    IntQueue matchQueue;
    MaxHeap leaderboard;
    NameTrie playerNames;                     // every name ever used (for autocomplete)
    VoiceRegistry voice;                      // voice-chat signaling bookkeeping (no audio here)
    std::string namesFilePath;                // "" = keep names in memory only (tests)
    std::map<std::string, GameRoom*> rooms;   // room lookup by code
    BoardArray layout;                        // sent to browsers once
    std::mt19937 rng;
    int nextPlayerNumber;
    int aiFailureCount;

    typedef std::vector<Outgoing> Out;

    ClientInfo* findClient(int connId) const;
    std::string makeRoomCode();
    std::string cleanName(const std::string& raw, const std::string& fallback) const;

    void send(Out& out, int connId, const Json& msg) const;
    void broadcast(Out& out, GameRoom* room, const Json& msg, const std::string& exceptId = "") const;
    void sendState(Out& out, GameRoom* room) const;
    Json leaderboardJson() const;
    Json boardJson() const;

    void doCreateRoom(ClientInfo& c, const Json& m, Out& out);
    void doJoinRoom(ClientInfo& c, const Json& m, Out& out);
    void doJoinQueue(ClientInfo& c, const Json& m, Out& out);
    void doLeaveQueue(ClientInfo& c, Out& out);
    void doLeaveRoom(ClientInfo& c, Out& out, bool notifyLeaver);
    void doReady(ClientInfo& c, const Json& m, Out& out);
    void doStart(ClientInfo& c, Out& out);
    void doRoll(ClientInfo& c, Out& out);
    void doMove(ClientInfo& c, const Json& m, Out& out);
    void doPlayAgain(ClientInfo& c, Out& out);
    void doCreateAIRoom(ClientInfo& c, const Json& m, Out& out);
    void doGetNameSuggestions(ClientInfo& c, const Json& m, Out& out);
    void rememberPlayerName(const ClientInfo& c);

    // ---- voice chat signaling (WebRTC): only relays small JSON messages inside one room ----
    void doVoiceJoin(ClientInfo& c, Out& out);
    void doVoiceLeave(ClientInfo& c, Out& out);
    void doVoiceSignal(ClientInfo& c, const Json& m, Out& out);
    void doVoiceMic(ClientInfo& c, const Json& m, Out& out);
    void voiceTellRoom(Out& out, GameRoom* room, const Json& msg, const std::string& exceptId);
    void voiceCleanup(ClientInfo& c, Out& out);   // the player left the room / disconnected
    void runAIStep(GameRoom* room, long long nowMs, Out& out);

    void joinRoom(ClientInfo& c, GameRoom* room, Out& out);
    void processQueue(Out& out);
    void sendQueueStatus(Out& out);
    void finishIfNeeded(GameRoom* room, Out& out);
};

#endif
