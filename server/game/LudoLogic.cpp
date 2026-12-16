#include "LudoLogic.h"

using namespace std;

LudoLogic::LudoLogic() : graph(HOME_BASE + 4), rng(random_device{}()) {
    buildGraph();
}

// Build the movement graph from the board. Every step a token can take is an edge.
void LudoLogic::buildGraph() {
    // 1) the shared 52-cell ring: i -> i+1 (wraps from 51 back to 0)
    for (int i = 0; i < BoardArray::TRACK_LEN; i++)
        graph.addEdge(i, (i + 1) % BoardArray::TRACK_LEN, -1);

    for (int seat = 0; seat < 4; seat++) {
        // 2) the entry cell (just before the player's start cell) branches into the
        //    private home path - only usable by that player (owner = seat)
        int entry = (BoardArray::startIndex(seat) + 50) % BoardArray::TRACK_LEN;
        graph.addEdge(entry, PATH_BASE + seat * 5, seat);
        // 3) home path cells in a line, then the final home vertex
        for (int k = 0; k < 4; k++) graph.addEdge(PATH_BASE + seat * 5 + k, PATH_BASE + seat * 5 + k + 1, seat);
        graph.addEdge(PATH_BASE + seat * 5 + 4, HOME_BASE + seat, seat);
    }
}

int LudoLogic::rollDice() {
    uniform_int_distribution<int> dist(1, 6);
    return dist(rng);
}

int LudoLogic::trackIndex(int seat, int progress) const {
    if (progress < PROGRESS_START || progress > PROGRESS_LAST_TRACK) return -1;
    return (BoardArray::startIndex(seat) + progress - 1) % BoardArray::TRACK_LEN;
}

int LudoLogic::graphNode(int seat, int progress) const {
    if (progress >= PROGRESS_START && progress <= PROGRESS_LAST_TRACK) return trackIndex(seat, progress);
    if (progress >= 52 && progress <= 56) return PATH_BASE + seat * 5 + (progress - 52);
    if (progress == PROGRESS_HOME) return HOME_BASE + seat;
    return -1;
}

bool LudoLogic::canMove(const Player& mover, int tokenId, int dice, string& why) const {
    if (dice < 1 || dice > 6) { why = "No valid dice value."; return false; }
    if (tokenId < 0 || tokenId >= TOKENS_PER_PLAYER) { why = "Invalid token."; return false; }
    int p = mover.tokens[tokenId];
    if (p == PROGRESS_REMOVED) { why = "This player has left the game."; return false; }
    if (p == PROGRESS_HOME) { why = "That token is already home."; return false; }
    if (p == PROGRESS_YARD) {
        if (dice != 6) { why = "You need a 6 to leave the yard."; return false; }
        return true;                       // yard -> start cell (progress 1)
    }
    int target = p + dice;
    if (target > PROGRESS_HOME) { why = "You need an exact roll to reach home."; return false; }
    // Route validation with the GRAPH: the cell `dice` steps ahead must be exactly
    // `dice` edges away from the current cell on this player's allowed paths.
    int from = graphNode(mover.seat, p);
    int to = graphNode(mover.seat, target);
    if (graph.bfsDistance(from, to, mover.seat) != dice) { why = "That route is not allowed."; return false; }
    return true;
}

int LudoLogic::legalTokens(const Player& mover, int dice, bool legal[TOKENS_PER_PLAYER]) const {
    int n = 0;
    string why;
    for (int t = 0; t < TOKENS_PER_PLAYER; t++) {
        legal[t] = canMove(mover, t, dice, why);
        if (legal[t]) n++;
    }
    return n;
}

MoveResult LudoLogic::applyMove(Player* all[], int n, Player& mover, int tokenId, int dice) {
    MoveResult r;
    if (!canMove(mover, tokenId, dice, r.error)) return r;

    r.from = mover.tokens[tokenId];
    r.to = (r.from == PROGRESS_YARD) ? PROGRESS_START : r.from + dice;
    mover.tokens[tokenId] = r.to;
    r.ok = true;

    // Capture: only on the shared track and never on a safe cell.
    int cell = trackIndex(mover.seat, r.to);
    if (cell >= 0 && !boardArray.isSafeTrack(cell)) {
        for (int i = 0; i < n; i++) {
            Player* other = all[i];
            if (other == &mover) continue;
            for (int t = 0; t < TOKENS_PER_PLAYER; t++) {
                if (trackIndex(other->seat, other->tokens[t]) == cell) {
                    other->tokens[t] = PROGRESS_YARD;     // sent back to the yard
                    r.capturedCount++;
                    r.capturedSeat = other->seat;
                }
            }
        }
    }
    r.reachedHome = (r.to == PROGRESS_HOME);
    r.won = (mover.tokensHome() == TOKENS_PER_PLAYER);
    return r;
}
