// MaxHeap.h - array-based binary max-heap of leaderboard entries.
// USED FOR: the global leaderboard (GameManager). The entry with the highest
// score is always at index 0. Parent of i = (i-1)/2, children = 2i+1 and 2i+2.
#ifndef LUDOVERSE_MAXHEAP_H
#define LUDOVERSE_MAXHEAP_H
#include <string>

struct LeaderboardEntry {
    std::string name;
    int score;
    int wins;
    int games;
    LeaderboardEntry() : score(0), wins(0), games(0) {}
};

class MaxHeap {
private:
    LeaderboardEntry* items;
    int capacity;
    int count;

    // true if a should be ranked ABOVE b (score, then wins, then name for a stable order)
    static bool higher(const LeaderboardEntry& a, const LeaderboardEntry& b) {
        if (a.score != b.score) return a.score > b.score;
        if (a.wins != b.wins) return a.wins > b.wins;
        return a.name < b.name;
    }

    void grow() {
        capacity *= 2;
        LeaderboardEntry* bigger = new LeaderboardEntry[capacity];
        for (int i = 0; i < count; i++) bigger[i] = items[i];
        delete[] items;
        items = bigger;
    }

    // siftUp: move an element up while it beats its parent. O(log n)
    void siftUp(int i) {
        while (i > 0) {
            int parent = (i - 1) / 2;
            if (!higher(items[i], items[parent])) break;
            swapItems(i, parent);
            i = parent;
        }
    }

    // siftDown: move an element down while a child beats it. O(log n)
    void siftDown(int i) {
        while (true) {
            int left = 2 * i + 1, right = 2 * i + 2, best = i;
            if (left < count && higher(items[left], items[best])) best = left;
            if (right < count && higher(items[right], items[best])) best = right;
            if (best == i) break;
            swapItems(i, best);
            i = best;
        }
    }

    void swapItems(int a, int b) {
        LeaderboardEntry tmp = items[a];
        items[a] = items[b];
        items[b] = tmp;
    }

public:
    MaxHeap() : capacity(8), count(0) { items = new LeaderboardEntry[capacity]; }
    ~MaxHeap() { delete[] items; }
    MaxHeap(const MaxHeap& other) : capacity(other.capacity), count(other.count) {
        items = new LeaderboardEntry[capacity];
        for (int i = 0; i < count; i++) items[i] = other.items[i];
    }
    MaxHeap& operator=(const MaxHeap&) = delete;

    int size() const { return count; }
    bool isEmpty() const { return count == 0; }

    // insert: add at the end, then sift up. O(log n)
    void insert(const LeaderboardEntry& e) {
        if (count == capacity) grow();
        items[count] = e;
        siftUp(count);
        count++;
    }

    // peekMax: best player without removing. O(1)
    bool peekMax(LeaderboardEntry& out) const {
        if (count == 0) return false;
        out = items[0];
        return true;
    }

    // extractMax: remove the root, move the last item to the root, sift down. O(log n)
    bool extractMax(LeaderboardEntry& out) {
        if (count == 0) return false;
        out = items[0];
        items[0] = items[count - 1];
        count--;
        if (count > 0) siftDown(0);
        return true;
    }

    // recordResult: after a game, add points to an existing player (find by name,
    // O(n)) then restore heap order (O(log n)); new players are inserted.
    void recordResult(const std::string& name, int points, bool won) {
        for (int i = 0; i < count; i++) {
            if (items[i].name == name) {
                items[i].score += points;
                items[i].games += 1;
                if (won) items[i].wins += 1;
                siftUp(i);     // score only grows, but sifting both ways is always safe
                siftDown(i);
                return;
            }
        }
        LeaderboardEntry e;
        e.name = name; e.score = points; e.games = 1; e.wins = won ? 1 : 0;
        insert(e);
    }

    // topN: ranked list WITHOUT damaging the real heap: copy the heap, then
    // extractMax n times. O(n + k log n)
    int topN(int n, LeaderboardEntry* out) const {
        MaxHeap copy(*this);
        int k = 0;
        while (k < n && copy.extractMax(out[k])) k++;
        return k;
    }
};

#endif
