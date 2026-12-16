#include "GameRoom.h"

using namespace std;

GameRoom::GameRoom(const string& code, bool isMatchmade)
    : scored(false), aiTimerSet(false), aiActAt(0), roomCode(code), matchmade(isMatchmade), state(LOBBY), turnQueue(MAX_PLAYERS),
      dice(0), awaitingMove(false), sixesInRow(0) {}

Player* GameRoom::findPlayer(const string& id) const {
    return players.findById(id);
}
Player* GameRoom::findBySeat(int seat) const {
    return players.findBySeat(seat);
}
bool GameRoom::hasPlayer(const string& id) const { return findPlayer(id) != nullptr; }

int GameRoom::humanCount() const {
    int n = 0;
    for (PlayerNode* node = players.getHead(); node != nullptr; node = node->next)
        if (node->data.connected && !node->data.isAI) n++;
    return n;
}

bool GameRoom::hasAI() const {
    for (PlayerNode* node = players.getHead(); node != nullptr; node = node->next)
        if (node->data.isAI) return true;
    return false;
}

bool GameRoom::currentIsAI() const {
    Player* p = findBySeat(currentSeat());
    return state == PLAYING && p != nullptr && p->isAI;
}

void GameRoom::readyAllAI() {
    for (PlayerNode* node = players.getHead(); node != nullptr; node = node->next)
        if (node->data.isAI) node->data.ready = true;
}

int GameRoom::connectedCount() const {
    return players.countConnected();
}

int GameRoom::collect(Player* out[]) const {
    int n = 0;
    for (PlayerNode* node = players.getHead(); node != nullptr; node = node->next) {
        out[n] = &node->data;
        n++;
    }
    return n;
}

// ---------------------------------------------------------------- turns
bool GameRoom::seatActive(int seat) const {
    Player* p = findBySeat(seat);
    return p != nullptr && p->connected;
}

int GameRoom::currentSeat() const {
    int seat;
    if (state != PLAYING || !turnQueue.front(seat)) return -1;
    return seat;
}

string GameRoom::currentPlayerId() const {
    Player* p = findBySeat(currentSeat());
    return p ? p->id : "";
}

// advanceTurn: pass the turn to the next ACTIVE player. We rotate the circular
// queue (front -> back) and stop at the first connected player; disconnected
// players are skipped. After at most one full lap we are back at the start.
void GameRoom::advanceTurn() {
    sixesInRow = 0;
    awaitingMove = false;
    int laps = turnQueue.size();
    for (int i = 0; i < laps; i++) {
        turnQueue.rotate();
        int seat;
        if (turnQueue.front(seat) && seatActive(seat)) return;
    }
}

// ---------------------------------------------------------------- lobby
bool GameRoom::addPlayer(const string& id, const string& name, int connId, string& err) {
    if (state != LOBBY) { err = "The game has already started."; return false; }
    if (isFull()) { err = "The room is full."; return false; }
    if (hasPlayer(id)) { err = "You are already in this room."; return false; }
    int seat = 0;                                  // lowest free colour
    while (findBySeat(seat) != nullptr) seat++;
    Player p;
    p.id = id; p.name = name; p.connId = connId; p.seat = seat;
    p.ready = false; p.connected = true;
    players.insertBack(p);                         // PlayerLinkedList: insert node
    if (host.empty()) host = id;
    return true;
}

// addAIPlayer: the computer opponent joins like any player, but it has no network
// connection (connId = -1) and is always ready.
bool GameRoom::addAIPlayer(const string& id, const string& name, string& err) {
    if (!addPlayer(id, name, -1, err)) return false;
    Player* ai = findPlayer(id);
    ai->isAI = true;
    ai->ready = true;
    return true;
}

void GameRoom::removePlayer(const string& id) {
    Player* p = findPlayer(id);
    if (!p) return;
    if (!p->connected) return;                     // already cleaned up: calling this again changes nothing
    if (state == PLAYING) {
        // Player-leave cleanup (the same code for LEAVE_ROOM and for a lost connection)
        bool hadTurn = (currentPlayerId() == id);

        p->connected = false;                      // 1) mark the player as gone (the node stays for the results)
        p->ready = false;
        p->removeTokens();                         // 2) all four tokens leave the board
        turnQueue.remove(p->seat);                 // 3) the seat leaves the circular turn queue
        if (hadTurn) {                             // 4) the turn passes on: the next seat is now at the front
            sixesInRow = 0;
            awaitingMove = false;
            message = p->name + " left. Next player's turn.";
        }
        if (connectedCount() == 1) {               // 5) only one player left: the match ends
            Player* last = players.findFirstConnected();
            finishGame(last->id, "All other players left - last player wins.");
        }
        return;
    }
    players.removeById(id);                        // linked list: unlink the node
    if (host == id) {
        Player* first = players.at(0);
        host = first ? first->id : "";
    }
}

bool GameRoom::setReady(const string& id, bool ready, string& err) {
    Player* p = findPlayer(id);
    if (!p) { err = "You are not in this room."; return false; }
    if (state != LOBBY) { err = "The game is not in the lobby."; return false; }
    p->ready = ready;
    return true;
}

bool GameRoom::startGame(const string& id, string& err) {
    if (!hasPlayer(id)) { err = "You are not in this room."; return false; }
    if (state != LOBBY) { err = "The game has already started."; return false; }
    if (id != host) { err = "Only the host can start the game."; return false; }
    if (players.size() < 2) { err = "At least 2 players are needed."; return false; }
    bool allReady = true;
    for (PlayerNode* node = players.getHead(); node != nullptr; node = node->next)
        if (node->data.id != host && !node->data.ready) allReady = false;
    if (!allReady) { err = "Not all players are ready."; return false; }

    for (PlayerNode* node = players.getHead(); node != nullptr; node = node->next)
        node->data.resetTokens();
    history.clear();
    turnQueue.clear();
    for (int seat = 0; seat < MAX_PLAYERS; seat++)       // enqueue seats in order
        if (findBySeat(seat)) turnQueue.enqueue(seat);
    dice = 0; rollerId = ""; awaitingMove = false; sixesInRow = 0; winnerId = ""; scored = false;
    aiTimerSet = false;
    state = PLAYING;
    message = findBySeat(currentSeat())->name + " rolls first.";
    return true;
}

bool GameRoom::playAgain(const string& id, string& err) {
    if (!hasPlayer(id)) { err = "You are not in this room."; return false; }
    if (state != FINISHED) { err = "The game is not finished yet."; return false; }
    // drop players who left during the game
    while (players.removeFirstDisconnected()) {}
    if (!hasPlayer(host)) { Player* first = players.at(0); host = first ? first->id : ""; }
    for (PlayerNode* node = players.getHead(); node != nullptr; node = node->next) {
        node->data.ready = false;
        node->data.resetTokens();
    }
    history.clear();
    dice = 0; rollerId = ""; awaitingMove = false; sixesInRow = 0; winnerId = "";
    aiTimerSet = false;
    state = LOBBY;
    message = "Back in the lobby.";
    return true;
}

// ---------------------------------------------------------------- gameplay
bool GameRoom::checkTurn(const string& id, string& err) const {
    Player* p = findPlayer(id);
    if (!p) { err = "You are not in this room."; return false; }
    if (state != PLAYING) { err = "The game is not running."; return false; }
    if (currentSeat() != p->seat) { err = "It is not your turn."; return false; }
    return true;
}

bool GameRoom::rollDice(const string& id, string& err) {
    if (!checkTurn(id, err)) return false;
    return rollDiceValue(id, logic.rollDice(), err);
}

bool GameRoom::rollDiceValue(const string& id, int value, string& err) {
    if (!checkTurn(id, err)) return false;
    if (awaitingMove) { err = "Move a token first - you already rolled."; return false; }
    if (value < 1 || value > 6) { err = "Invalid dice value."; return false; }

    Player* me = findPlayer(id);
    dice = value;
    rollerId = id;
    sixesInRow = (value == 6) ? sixesInRow + 1 : 0;

    if (sixesInRow == 3) {                         // rule: three sixes in a row = turn lost
        message = me->name + " rolled three 6s in a row - turn lost!";
        advanceTurn();
        return true;
    }
    bool legal[TOKENS_PER_PLAYER];
    if (logic.legalTokens(*me, dice, legal) == 0) {  // rule: no legal move = turn passes
        message = me->name + " rolled " + to_string(dice) + " - no legal move.";
        advanceTurn();
        return true;
    }
    awaitingMove = true;
    message = me->name + " rolled " + to_string(dice) + (me->isAI ? "." : ". Choose a token.");
    return true;
}

bool GameRoom::moveToken(const string& id, int tokenId, string& err) {
    if (!checkTurn(id, err)) return false;
    if (!awaitingMove) { err = "Roll the dice first."; return false; }

    Player* me = findPlayer(id);
    Player* all[MAX_PLAYERS];
    int n = collect(all);
    MoveResult r = logic.applyMove(all, n, *me, tokenId, dice);
    if (!r.ok) { err = r.error; return false; }

    MoveRecord rec;                                // remember the move: STACK push
    rec.seat = me->seat; rec.playerName = me->name; rec.tokenId = tokenId;
    rec.dice = dice; rec.from = r.from; rec.to = r.to; rec.captured = r.capturedCount;
    history.push(rec);

    awaitingMove = false;
    message = me->name + " moved token " + to_string(tokenId + 1) + ".";
    if (r.capturedCount > 0) message += " Captured " + string(COLOR_NAMES[r.capturedSeat]) + "!";
    if (r.reachedHome) message += " A token reached home!";

    if (r.won) { finishGame(id, me->name + " got all tokens home!"); return true; }

    bool extraTurn = (dice == 6) || r.capturedCount > 0 || r.reachedHome;
    if (extraTurn) message += " Roll again.";
    else advanceTurn();
    return true;
}

void GameRoom::finishGame(const string& winner, const string& why) {
    state = FINISHED;
    winnerId = winner;
    awaitingMove = false;
    message = why;
}

// ---------------------------------------------------------------- scoring
int GameRoom::pointsFor(const Player& p) const {
    return p.tokensHome() * 10 + (p.id == winnerId ? 50 : 0);
}

// betterRank: true if player a must be listed above player b.
// Winner first, then more tokens home, then more total progress.
bool GameRoom::betterRank(Player* a, Player* b) const {
    if ((a->id == winnerId) != (b->id == winnerId)) return a->id == winnerId;
    if (a->tokensHome() != b->tokensHome()) return a->tokensHome() > b->tokensHome();
    return a->totalProgress() > b->totalProgress();
}

// rankedPlayers: fills out[] with the players in final ranking order.
int GameRoom::rankedPlayers(Player* out[]) const {
    int n = collect(out);
    for (int i = 1; i < n; i++) {                  // insertion sort (n <= 4)
        Player* key = out[i];
        int j = i - 1;
        while (j >= 0 && betterRank(key, out[j])) {
            out[j + 1] = out[j];
            j--;
        }
        out[j + 1] = key;
    }
    return n;
}

// ---------------------------------------------------------------- JSON
Json GameRoom::toJson() const {
    static const char* statusNames[3] = {"LOBBY", "PLAYING", "FINISHED"};
    Json j = Json::object();
    j.set("type", "GAME_STATE");
    j.set("roomCode", roomCode);
    j.set("status", statusNames[state]);
    j.set("hostId", host);
    j.set("matchmade", matchmade);
    j.set("message", message);

    Json plist = Json::array();
    for (PlayerNode* node = players.getHead(); node != nullptr; node = node->next) {
        const Player& p = node->data;
        Json pj = Json::object();
        pj.set("id", p.id); pj.set("name", p.name); pj.set("seat", p.seat);
        pj.set("color", COLOR_NAMES[p.seat]);
        pj.set("ready", p.ready); pj.set("connected", p.connected);
        pj.set("home", p.tokensHome());
        pj.set("isAI", p.isAI);
        Json toks = Json::array();
        // A player who left sends NO tokens, so no browser can draw them (their progress is -1 anyway).
        for (int t = 0; t < TOKENS_PER_PLAYER && p.connected; t++) {
            int row = 0, col = 0;
            logic.board().coordinates(p.seat, t, p.tokens[t], row, col);
            Json tj = Json::object();
            tj.set("id", t); tj.set("progress", p.tokens[t]); tj.set("row", row); tj.set("col", col);
            toks.push(tj);
        }
        pj.set("tokens", toks);
        plist.push(pj);
    }
    j.set("players", plist);

    j.set("currentPlayer", state == PLAYING ? currentPlayerId() : string(""));
    j.set("dice", dice);
    j.set("rollerId", rollerId);
    j.set("awaitingMove", awaitingMove);
    j.set("aiThinking", currentIsAI());          // lets the browser show "Ludo AI is thinking..."

    Json legalList = Json::array();
    if (awaitingMove) {
        Player* cur = findBySeat(currentSeat());
        bool legal[TOKENS_PER_PLAYER];
        if (cur && logic.legalTokens(*cur, dice, legal) > 0)
            for (int t = 0; t < TOKENS_PER_PLAYER; t++) if (legal[t]) legalList.push(t);
    }
    j.set("legalTokens", legalList);

    Json hist = Json::array();                     // newest first = reading the STACK from the top
    for (int depth = 0; depth < 10; depth++) {
        MoveRecord rec;
        if (!history.peekAt(depth, rec)) break;
        Json hj = Json::object();
        hj.set("player", rec.playerName); hj.set("color", COLOR_NAMES[rec.seat]);
        hj.set("token", rec.tokenId + 1); hj.set("dice", rec.dice);
        hj.set("from", rec.from); hj.set("to", rec.to); hj.set("captured", rec.captured);
        hist.push(hj);
    }
    j.set("history", hist);
    j.set("winner", winnerId);
    return j;
}

Json GameRoom::diceResultJson() const {
    Json j = Json::object();
    j.set("type", "DICE_RESULT");
    j.set("roomCode", roomCode);
    j.set("diceValue", dice);
    j.set("playerId", rollerId);
    j.set("currentPlayer", currentPlayerId());
    j.set("awaitingMove", awaitingMove);
    j.set("message", message);
    return j;
}

Json GameRoom::gameOverJson() const {
    Json j = Json::object();
    j.set("type", "GAME_OVER");
    j.set("roomCode", roomCode);
    j.set("winner", winnerId);
    j.set("message", message);
    Player* ranked[MAX_PLAYERS];
    int n = rankedPlayers(ranked);
    Json arr = Json::array();
    for (int i = 0; i < n; i++) {
        Json r = Json::object();
        r.set("rank", i + 1); r.set("id", ranked[i]->id); r.set("name", ranked[i]->name);
        r.set("color", COLOR_NAMES[ranked[i]->seat]); r.set("home", ranked[i]->tokensHome());
        r.set("isAI", ranked[i]->isAI);
        r.set("points", pointsFor(*ranked[i]));
        arr.push(r);
    }
    j.set("rankings", arr);
    return j;
}
