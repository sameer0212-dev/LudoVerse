// Player.h - data about one player inside a room.
#ifndef LUDOVERSE_PLAYER_H
#define LUDOVERSE_PLAYER_H
#include <string>
#include "Token.h"

struct Player {
    std::string id;     // e.g. "P101" - assigned by the server
    std::string name;
    int connId;         // which network connection this player uses
    int seat;           // 0..3 = colour (red, green, yellow, blue)
    bool ready;
    bool connected;     // false after the player left / disconnected during a running game
    bool isAI;          // true for the computer-controlled "Ludo AI" opponent (no network connection)
    int tokens[TOKENS_PER_PLAYER];  // progress of each token (see Token.h)

    Player() : connId(-1), seat(0), ready(false), connected(true), isAI(false) { resetTokens(); }

    void resetTokens() { for (int i = 0; i < TOKENS_PER_PLAYER; i++) tokens[i] = PROGRESS_YARD; }

    // removeTokens: the player left the game, so all four tokens leave the board.
    // (Different from resetTokens(): tokens in the yard are still drawn on the board.)
    void removeTokens() { for (int i = 0; i < TOKENS_PER_PLAYER; i++) tokens[i] = PROGRESS_REMOVED; }

    int tokensHome() const {
        int n = 0;
        for (int i = 0; i < TOKENS_PER_PLAYER; i++) if (tokens[i] == PROGRESS_HOME) n++;
        return n;
    }
    int totalProgress() const {
        int sum = 0;
        for (int i = 0; i < TOKENS_PER_PLAYER; i++) sum += tokens[i];
        return sum;
    }
};

#endif
