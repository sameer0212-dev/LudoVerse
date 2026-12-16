// PlayerLinkedList.h - singly linked list of Player objects (Node class +
// manager class).
// USED FOR: the players inside each GameRoom. A player is inserted when they
// join and unlinked when they leave. Traversal (head -> tail) builds the lobby
// list and the list of people who receive a broadcast.
#ifndef LUDOVERSE_PLAYERLINKEDLIST_H
#define LUDOVERSE_PLAYERLINKEDLIST_H

#include <string>
#include "../game/Player.h"

class PlayerNode {
public:
    Player data;
    PlayerNode* next;
    explicit PlayerNode(const Player& value) : data(value), next(nullptr) {}
};

class PlayerLinkedList {
private:
    PlayerNode* head;
    PlayerNode* tail;
    int count;

    // unlink one node (prev = the node before it, or nullptr if cur is the head).
    // Handles the three cases: first node, middle node, last node.
    void unlink(PlayerNode* prev, PlayerNode* cur) {
        if (prev == nullptr) head = cur->next;   // case 1: removing the first node
        else prev->next = cur->next;             // case 2: middle (or last) node
        if (cur == tail) tail = prev;            // case 3: last node -> new tail
        delete cur;
        count--;
    }

public:
    PlayerLinkedList() : head(nullptr), tail(nullptr), count(0) {}
    ~PlayerLinkedList() { clear(); }
    PlayerLinkedList(const PlayerLinkedList&) = delete;
    PlayerLinkedList& operator=(const PlayerLinkedList&) = delete;

    int size() const { return count; }
    bool isEmpty() const { return count == 0; }

    // The first node: callers walk the list with  for (n = getHead(); n != nullptr; n = n->next)
    PlayerNode* getHead() const { return head; }

    // insertBack: a new player joins at the end. O(1) thanks to the tail pointer.
    void insertBack(const Player& value) {
        PlayerNode* node = new PlayerNode(value);
        if (tail == nullptr) {
            head = node;
            tail = node;
        } else {
            tail->next = node;
            tail = node;
        }
        count++;
    }

    // insertFront: O(1)
    void insertFront(const Player& value) {
        PlayerNode* node = new PlayerNode(value);
        node->next = head;
        head = node;
        if (tail == nullptr) tail = node;
        count++;
    }

    // removeById: unlink the player with this id. O(n)
    bool removeById(const std::string& id) {
        PlayerNode* prev = nullptr;
        PlayerNode* cur = head;
        while (cur != nullptr) {
            if (cur->data.id == id) {
                unlink(prev, cur);
                return true;
            }
            prev = cur;
            cur = cur->next;
        }
        return false;
    }

    // removeFirstDisconnected: unlink the first player who has left. O(n)
    bool removeFirstDisconnected() {
        PlayerNode* prev = nullptr;
        PlayerNode* cur = head;
        while (cur != nullptr) {
            if (!cur->data.connected) {
                unlink(prev, cur);
                return true;
            }
            prev = cur;
            cur = cur->next;
        }
        return false;
    }

    // findById / findBySeat / findFirstConnected: traverse and return a pointer
    // to the player's data (or nullptr). O(n)
    Player* findById(const std::string& id) const {
        for (PlayerNode* cur = head; cur != nullptr; cur = cur->next)
            if (cur->data.id == id) return &cur->data;
        return nullptr;
    }

    Player* findBySeat(int seat) const {
        for (PlayerNode* cur = head; cur != nullptr; cur = cur->next)
            if (cur->data.seat == seat) return &cur->data;
        return nullptr;
    }

    Player* findFirstConnected() const {
        for (PlayerNode* cur = head; cur != nullptr; cur = cur->next)
            if (cur->data.connected) return &cur->data;
        return nullptr;
    }

    // countConnected: how many players are still connected. O(n)
    int countConnected() const {
        int n = 0;
        for (PlayerNode* cur = head; cur != nullptr; cur = cur->next)
            if (cur->data.connected) n++;
        return n;
    }

    // at(i): i-th player (0-based) or nullptr. O(n)
    Player* at(int index) const {
        if (index < 0 || index >= count) return nullptr;
        PlayerNode* cur = head;
        for (int i = 0; i < index; i++) cur = cur->next;
        return &cur->data;
    }

    void clear() {
        while (head != nullptr) {
            PlayerNode* next = head->next;
            delete head;
            head = next;
        }
        tail = nullptr;
        count = 0;
    }
};

#endif
