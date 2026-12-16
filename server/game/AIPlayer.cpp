#include "AIPlayer.h"

using namespace std;

// Score table (the order of the numbers is the order of the priorities):
//   reach home 1000 > capture 500 each > enter home path 150 > safe square 100
//   > bring a token out 80 > progress (the token's new progress number, max 57)
//   minus 40 for every opponent that could capture the token afterwards,
//   plus 60 when the move takes a token out of danger.
static const int SCORE_HOME = 1000;
static const int SCORE_CAPTURE = 500;
static const int SCORE_HOME_PATH = 150;
static const int SCORE_SAFE_SQUARE = 100;
static const int SCORE_LEAVE_YARD = 80;
static const int PENALTY_PER_THREAT = 40;
static const int BONUS_ESCAPE = 60;

int AIPlayer::threatsOnCell(int seat, int cell, Player* all[], int n, const LudoLogic& logic) {
    if (cell < 0 || logic.board().isSafeTrack(cell)) return 0;       // off the track or safe: no danger
    int threats = 0;
    for (int i = 0; i < n; i++) {
        if (all[i]->seat == seat) continue;                          // only opponents
        for (int t = 0; t < TOKENS_PER_PLAYER; t++) {
            int theirCell = logic.trackIndex(all[i]->seat, all[i]->tokens[t]);
            if (theirCell < 0) continue;                             // yard, home path, home or removed
            int gap = (cell - theirCell + BoardArray::TRACK_LEN) % BoardArray::TRACK_LEN;
            if (gap >= 1 && gap <= 6) threats++;                     // one dice roll away
        }
    }
    return threats;
}

int AIPlayer::opponentsOnCell(int seat, int cell, Player* all[], int n, const LudoLogic& logic) {
    int count = 0;
    for (int i = 0; i < n; i++) {
        if (all[i]->seat == seat) continue;
        for (int t = 0; t < TOKENS_PER_PLAYER; t++)
            if (logic.trackIndex(all[i]->seat, all[i]->tokens[t]) == cell) count++;
    }
    return count;
}

int AIPlayer::scoreMove(const Player& me, int tokenId, int dice,
                        Player* all[], int n, const LudoLogic& logic) {
    int from = me.tokens[tokenId];
    int to = (from == PROGRESS_YARD) ? PROGRESS_START : from + dice;
    int cell = logic.trackIndex(me.seat, to);          // -1 if the token ends off the shared track
    int score = 0;

    if (to == PROGRESS_HOME) score += SCORE_HOME;                             // 1. winning move
    if (cell >= 0 && !logic.board().isSafeTrack(cell))                        // 2. capture
        score += SCORE_CAPTURE * opponentsOnCell(me.seat, cell, all, n, logic);
    if (cell >= 0 && logic.board().isSafeTrack(cell)) score += SCORE_SAFE_SQUARE;   // 3. safe square
    if (to >= 52 && to < PROGRESS_HOME) score += SCORE_HOME_PATH;             // private path = safe
    if (from == PROGRESS_YARD) score += SCORE_LEAVE_YARD;                     // 4. bring a token out
    score += to;                                                              // 5. progress

    int dangerBefore = threatsOnCell(me.seat, logic.trackIndex(me.seat, from), all, n, logic);
    int dangerAfter = threatsOnCell(me.seat, cell, all, n, logic);
    score -= PENALTY_PER_THREAT * dangerAfter;                                // 6. avoid risk
    if (dangerBefore > 0 && dangerAfter == 0) score += BONUS_ESCAPE;          // run away from danger
    return score;
}

int AIPlayer::chooseToken(const Player& me, int dice,
                          Player* all[], int n, const LudoLogic& logic) {
    bool legal[TOKENS_PER_PLAYER];
    if (logic.legalTokens(me, dice, legal) == 0) return -1;     // the server's own rule check

    int bestToken = -1;
    int bestScore = 0;
    for (int t = 0; t < TOKENS_PER_PLAYER; t++) {
        if (!legal[t]) continue;                                 // never consider an illegal move
        int score = scoreMove(me, t, dice, all, n, logic);
        if (bestToken == -1 || score > bestScore) {              // strictly better: lowest token wins ties
            bestToken = t;
            bestScore = score;
        }
    }
    return bestToken;
}
