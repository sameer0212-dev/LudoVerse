// MoveHistoryStack.h - LIFO stack of finished moves, built from linked nodes
// (Last In, First Out).
// USED FOR: move history in GameRoom. Every completed move is pushed; the most
// recent moves are read from the top (newest first) for the history panel.
#ifndef LUDOVERSE_MOVEHISTORYSTACK_H
#define LUDOVERSE_MOVEHISTORYSTACK_H

#include <string>

// One finished move. from/to are token "progress" numbers (see Token.h).
struct MoveRecord {
    int seat;
    std::string playerName;
    int tokenId, dice, from, to, captured;
    MoveRecord() : seat(0), tokenId(0), dice(0), from(0), to(0), captured(0) {}
};

class MoveNode {
public:
    MoveRecord data;
    MoveNode* below;
    explicit MoveNode(const MoveRecord& value) : data(value), below(nullptr) {}
};

class MoveHistoryStack {
private:
    MoveNode* topNode;
    int count;

public:
    MoveHistoryStack() : topNode(nullptr), count(0) {}
    ~MoveHistoryStack() { clear(); }
    MoveHistoryStack(const MoveHistoryStack&) = delete;
    MoveHistoryStack& operator=(const MoveHistoryStack&) = delete;

    bool isEmpty() const { return count == 0; }
    int size() const { return count; }

    // push: put a new move on top. O(1)
    void push(const MoveRecord& value) {
        MoveNode* node = new MoveNode(value);
        node->below = topNode;
        topNode = node;
        count++;
    }

    // pop: remove and return the top move. O(1)
    bool pop(MoveRecord& out) {
        if (topNode == nullptr) return false;
        MoveNode* old = topNode;
        out = old->data;
        topNode = old->below;
        delete old;
        count--;
        return true;
    }

    // peek: look at the top without removing it. O(1)
    bool peek(MoveRecord& out) const {
        if (topNode == nullptr) return false;
        out = topNode->data;
        return true;
    }

    // peekAt(depth): 0 = top (newest), 1 = the one below, ... O(depth)
    bool peekAt(int depth, MoveRecord& out) const {
        if (depth < 0 || depth >= count) return false;
        MoveNode* cur = topNode;
        for (int i = 0; i < depth; i++) cur = cur->below;
        out = cur->data;
        return true;
    }

    void clear() {
        MoveRecord tmp;
        while (pop(tmp)) {}
    }
};

#endif
