// TurnQueue.h - circular queue of ints stored in a fixed-size array whose
// indexes wrap around.
// USED FOR: player turn order in GameRoom. Seats 0..3 sit in the queue; the
// front is "whose turn it is". Passing the turn = dequeue front + enqueue back,
// so the order goes P1 -> P2 -> P3 -> P4 -> P1 ... (circular wraparound).
#ifndef LUDOVERSE_TURNQUEUE_H
#define LUDOVERSE_TURNQUEUE_H

class TurnQueue {
private:
    int* data;
    int capacity;
    int frontIndex;  // index of the first element
    int count;       // number of stored elements

public:
    explicit TurnQueue(int cap = 4) : capacity(cap), frontIndex(0), count(0) {
        data = new int[capacity];
    }
    ~TurnQueue() { delete[] data; }
    TurnQueue(const TurnQueue&) = delete;
    TurnQueue& operator=(const TurnQueue&) = delete;

    bool isEmpty() const { return count == 0; }
    bool isFull() const { return count == capacity; }
    int size() const { return count; }

    // enqueue: the rear position is (front + count) % capacity -> WRAPS AROUND. O(1)
    bool enqueue(int value) {
        if (isFull()) return false;
        int rear = (frontIndex + count) % capacity;
        data[rear] = value;
        count++;
        return true;
    }

    // dequeue: remove the front and move frontIndex forward (wrapping). O(1)
    bool dequeue(int& out) {
        if (isEmpty()) return false;
        out = data[frontIndex];
        frontIndex = (frontIndex + 1) % capacity;
        count--;
        return true;
    }

    // front: whose turn is it? O(1)
    bool front(int& out) const {
        if (isEmpty()) return false;
        out = data[frontIndex];
        return true;
    }

    // rotate: send the front element to the back (pass the turn). O(1)
    bool rotate() {
        int value;
        if (!dequeue(value)) return false;
        return enqueue(value);
    }

    // remove: take one value out of the queue (a player left the game). The order of
    // the other elements - and who is at the front - is kept. O(n)
    bool remove(int value) {
        bool found = false;
        int originalSize = count;
        for (int i = 0; i < originalSize; i++) {
            int item = 0;
            dequeue(item);
            if (item == value && !found) found = true;   // drop it
            else enqueue(item);                          // everybody else goes back in the same order
        }
        return found;
    }

    // peekAt(i): i-th element from the front (0 = front), for display/tests.
    bool peekAt(int i, int& out) const {
        if (i < 0 || i >= count) return false;
        out = data[(frontIndex + i) % capacity];
        return true;
    }

    void clear() {
        frontIndex = 0;
        count = 0;
    }
};

#endif
