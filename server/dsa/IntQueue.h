// IntQueue.h - FIFO queue of ints built from linked nodes (First In, First Out).
// USED FOR: the matchmaking queue (GameManager stores connection ids) and the
// BFS search in Graph.h (stores vertex numbers).
#ifndef LUDOVERSE_INTQUEUE_H
#define LUDOVERSE_INTQUEUE_H

class IntQueueNode {
public:
    int data;
    IntQueueNode* next;
    explicit IntQueueNode(int value) : data(value), next(nullptr) {}
};

class IntQueue {
private:
    IntQueueNode* frontNode;  // oldest element (leaves first)
    IntQueueNode* rearNode;   // newest element (joins here)
    int count;

public:
    IntQueue() : frontNode(nullptr), rearNode(nullptr), count(0) {}
    ~IntQueue() { clear(); }
    IntQueue(const IntQueue&) = delete;             // no accidental copies (would double-delete)
    IntQueue& operator=(const IntQueue&) = delete;

    bool isEmpty() const { return count == 0; }
    int size() const { return count; }

    // enqueue: add at the REAR. O(1)
    void enqueue(int value) {
        IntQueueNode* node = new IntQueueNode(value);
        if (rearNode == nullptr) {
            frontNode = node;
            rearNode = node;
        } else {
            rearNode->next = node;
            rearNode = node;
        }
        count++;
    }

    // dequeue: remove from the FRONT and give the value back. O(1)
    bool dequeue(int& out) {
        if (frontNode == nullptr) return false;
        IntQueueNode* old = frontNode;
        out = old->data;
        frontNode = old->next;
        if (frontNode == nullptr) rearNode = nullptr;  // queue became empty
        delete old;
        count--;
        return true;
    }

    // front: look at the oldest element without removing it. O(1)
    bool front(int& out) const {
        if (frontNode == nullptr) return false;
        out = frontNode->data;
        return true;
    }

    // peekAt(i): i-th waiting element (0 = front). Used to tell each waiting
    // player their position in line. O(i)
    bool peekAt(int i, int& out) const {
        if (i < 0 || i >= count) return false;
        IntQueueNode* cur = frontNode;
        for (int k = 0; k < i; k++) cur = cur->next;
        out = cur->data;
        return true;
    }

    bool contains(int value) const {
        for (IntQueueNode* cur = frontNode; cur != nullptr; cur = cur->next)
            if (cur->data == value) return true;
        return false;
    }

    // removeValue: remove a waiting element from ANYWHERE (e.g. a player who
    // disconnects while waiting). O(n)
    bool removeValue(int value) {
        IntQueueNode* prev = nullptr;
        IntQueueNode* cur = frontNode;
        while (cur != nullptr) {
            if (cur->data == value) {
                if (prev != nullptr) prev->next = cur->next;
                else frontNode = cur->next;
                if (cur == rearNode) rearNode = prev;
                delete cur;
                count--;
                return true;
            }
            prev = cur;
            cur = cur->next;
        }
        return false;
    }

    void clear() {
        int tmp;
        while (dequeue(tmp)) {}
    }
};

#endif
