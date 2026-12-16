// GameRoom.h - one room: lobby, players, turn order, move history and the match.
// It combines DSA structures with the rules in LudoLogic:
//   PlayerLinkedList   -> players in the room
//   TurnQueue          -> turn order (seats), a circular queue
//   MoveHistoryStack   -> move history
// No networking here: GameManager calls these methods and sends the results.
#ifndef LUDOVERSE_GAMEROOM_H
#define LUDOVERSE_GAMEROOM_H
#include <string>
#include "LudoLogic.h"
#include "../dsa/PlayerLinkedList.h"
#include "../dsa/TurnQueue.h"
#include "../dsa/MoveHistoryStack.h"
#include "../protocol/Json.h"

class GameRoom {
public:
    enum Status { LOBBY, PLAYING, FINISHED };

    GameRoom(const std::string& roomCode, bool matchmade);

    const std::string& code() const { return roomCode; }
    Status status() const { return state; }
    bool isMatchmade() const { return matchmade; }
    const std::string& hostId() const { return host; }
    const std::string& winner() const { return winnerId; }
    int playerCount() const { return players.size(); }
    int connectedCount() const;                 // connected players (humans + AI)
    int humanCount() const;                     // connected HUMAN players only
    bool hasAI() const;
    bool isFull() const { return players.size() >= MAX_PLAYERS; }
    bool hasPlayer(const std::string& id) const;
    const PlayerLinkedList& playerList() const { return players; }
    int currentSeat() const;                    // seat whose turn it is (-1 if none)
    std::string currentPlayerId() const;

    // ---- lobby ----
    bool addPlayer(const std::string& id, const std::string& name, int connId, std::string& err);
    bool addAIPlayer(const std::string& id, const std::string& name, std::string& err);
    void readyAllAI();                          // AI players are always ready
    void removePlayer(const std::string& id);   // leave / disconnect
    bool setReady(const std::string& id, bool ready, std::string& err);
    bool startGame(const std::string& id, std::string& err);
    bool playAgain(const std::string& id, std::string& err);

    // ---- gameplay ----
    bool rollDice(const std::string& id, std::string& err);                  // random value
    bool rollDiceValue(const std::string& id, int value, std::string& err);  // fixed value (tests)
    bool moveToken(const std::string& id, int tokenId, std::string& err);

    // ---- data for the network layer ----
    Json toJson() const;                // full GAME_STATE message
    Json diceResultJson() const;        // DICE_RESULT message
    Json gameOverJson() const;          // GAME_OVER message
    int pointsFor(const Player& p) const;
    int lastDice() const { return dice; }
    bool awaitingMoveFlag() const { return awaitingMove; }
    const MoveHistoryStack& moveHistory() const { return history; }
    LudoLogic& rules() { return logic; }
    Player* findPlayer(const std::string& id) const;
    int playerArray(Player* out[]) const { return collect(out); }   // all players as pointers (for the AI)
    bool currentIsAI() const;                   // is it an AI player's turn?

    // ---- AI timer: the server waits a moment before the AI acts (never with sleep()) ----
    bool aiTimerIsSet() const { return aiTimerSet; }
    long long aiDueTime() const { return aiActAt; }
    void setAiTimer(long long dueTime) { aiTimerSet = true; aiActAt = dueTime; }
    void clearAiTimer() { aiTimerSet = false; }

    bool resultsRecorded() const { return scored; }
    void markResultsRecorded() { scored = true; }

private:
    bool scored;               // leaderboard already updated for this game?
    bool aiTimerSet;           // an AI action is scheduled
    long long aiActAt;         // server time (ms) when the AI may act
    std::string roomCode;
    bool matchmade;
    Status state;
    std::string host;
    PlayerLinkedList players;
    TurnQueue turnQueue;
    MoveHistoryStack history;
    LudoLogic logic;

    int dice;                  // last rolled value (0 = none yet)
    std::string rollerId;      // who rolled it
    bool awaitingMove;         // a roll is waiting for the player to choose a token
    int sixesInRow;
    std::string winnerId;
    std::string message;

    Player* findBySeat(int seat) const;
    bool seatActive(int seat) const;
    void advanceTurn();
    int collect(Player* out[]) const;
    int rankedPlayers(Player* out[]) const;
    bool betterRank(Player* a, Player* b) const;   // is a ranked above b?
    void finishGame(const std::string& winner, const std::string& why);
    bool checkTurn(const std::string& id, std::string& err) const;
};

#endif
