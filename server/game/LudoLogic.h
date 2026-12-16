// LudoLogic.h - the pure Ludo RULES. No sockets, no rooms, no JSON in here.
// It owns the 2D board (BoardArray) and the movement graph (Graph).
#ifndef LUDOVERSE_LUDOLOGIC_H
#define LUDOVERSE_LUDOLOGIC_H
#include <random>
#include <string>
#include "Player.h"
#include "../dsa/BoardArray.h"
#include "../dsa/Graph.h"

struct MoveResult {
    bool ok;
    std::string error;
    int from, to;          // progress before / after
    int capturedCount;     // opponent tokens sent back to their yards
    int capturedSeat;      // colour of the captured player (-1 if none)
    bool reachedHome;
    bool won;              // all four tokens are home
    MoveResult() : ok(false), from(0), to(0), capturedCount(0), capturedSeat(-1), reachedHome(false), won(false) {}
};

class LudoLogic {
public:
    // Graph vertex numbering: 0..51 track, 52+seat*5+k home path, 72+seat home.
    static const int PATH_BASE = 52;
    static const int HOME_BASE = 72;

    LudoLogic();

    const BoardArray& board() const { return boardArray; }

    int rollDice();                                  // server-side random 1..6

    // Track cell (0..51) of a token, or -1 if not on the shared track.
    int trackIndex(int seat, int progress) const;

    // Graph vertex of a token position (-1 for the yard).
    int graphNode(int seat, int progress) const;

    // Is `tokenId` of `mover` allowed to move `dice` steps? (explains why not)
    bool canMove(const Player& mover, int tokenId, int dice, std::string& why) const;

    // Fills legal[0..3]; returns how many tokens can move.
    int legalTokens(const Player& mover, int dice, bool legal[TOKENS_PER_PLAYER]) const;

    // Performs the move (after validating it) and handles captures.
    // `all` = every player in the room (needed for captures).
    MoveResult applyMove(Player* all[], int n, Player& mover, int tokenId, int dice);

private:
    BoardArray boardArray;
    Graph graph;
    std::mt19937 rng;

    void buildGraph();
};

#endif
