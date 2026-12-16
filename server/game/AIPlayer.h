// AIPlayer.h - the computer opponent "Ludo AI": a simple RULE-BASED player (no machine learning).
// It never moves tokens itself. It only looks at the position, gives every LEGAL move a score
// and tells the server which token it wants to move. The server then plays that move
// through the normal GameRoom::moveToken(), exactly like a human click.
#ifndef LUDOVERSE_AIPLAYER_H
#define LUDOVERSE_AIPLAYER_H

#include "Player.h"
#include "LudoLogic.h"

class AIPlayer {
public:
    // Score of moving token `tokenId` by `dice` (higher = better). Only call for legal moves.
    static int scoreMove(const Player& me, int tokenId, int dice,
                         Player* all[], int n, const LudoLogic& logic);

    // The best LEGAL token to move, or -1 if no token can move. Ties go to the lowest
    // token number, so the AI is deterministic.
    static int chooseToken(const Player& me, int dice,
                           Player* all[], int n, const LudoLogic& logic);

private:
    // How many opponent tokens could capture a token standing on this track cell
    // (they are 1..6 cells behind it). 0 on safe cells and off the track.
    static int threatsOnCell(int seat, int cell, Player* all[], int n, const LudoLogic& logic);

    // How many opponent tokens stand on this track cell (they would be captured).
    static int opponentsOnCell(int seat, int cell, Player* all[], int n, const LudoLogic& logic);
};

#endif
