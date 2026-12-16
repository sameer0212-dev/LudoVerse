// ClientLinkedList.h - singly linked list of every connected client.
// USED FOR: GameManager::clients. A client is inserted when its WebSocket
// connects and unlinked when it disconnects.
#ifndef LUDOVERSE_CLIENTLINKEDLIST_H
#define LUDOVERSE_CLIENTLINKEDLIST_H

#include <string>

// What the server remembers about one connection.
struct ClientInfo {
    int connId;
    std::string playerId;
    std::string name;
    std::string roomCode;   // empty = not in a room
    bool inQueue;
    ClientInfo() : connId(-1), inQueue(false) {}
};

class ClientNode {
public:
    ClientInfo data;
    ClientNode* next;
    explicit ClientNode(const ClientInfo& value) : data(value), next(nullptr) {}
};

class ClientLinkedList {
private:
    ClientNode* head;
    ClientNode* tail;
    int count;

public:
    ClientLinkedList() : head(nullptr), tail(nullptr), count(0) {}
    ~ClientLinkedList() { clear(); }
    ClientLinkedList(const ClientLinkedList&) = delete;
    ClientLinkedList& operator=(const ClientLinkedList&) = delete;

    int size() const { return count; }
    bool isEmpty() const { return count == 0; }
    ClientNode* getHead() const { return head; }

    // insertBack: a new client connects. O(1)
    void insertBack(const ClientInfo& value) {
        ClientNode* node = new ClientNode(value);
        if (tail == nullptr) {
            head = node;
            tail = node;
        } else {
            tail->next = node;
            tail = node;
        }
        count++;
    }

    // findByConnId: traverse the list. O(n)
    ClientInfo* findByConnId(int connId) const {
        for (ClientNode* cur = head; cur != nullptr; cur = cur->next)
            if (cur->data.connId == connId) return &cur->data;
        return nullptr;
    }

    // removeByConnId: unlink a client (first, middle or last node). O(n)
    bool removeByConnId(int connId) {
        ClientNode* prev = nullptr;
        ClientNode* cur = head;
        while (cur != nullptr) {
            if (cur->data.connId == connId) {
                if (prev == nullptr) head = cur->next;   // first node
                else prev->next = cur->next;             // middle or last node
                if (cur == tail) tail = prev;            // last node -> new tail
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
        while (head != nullptr) {
            ClientNode* next = head->next;
            delete head;
            head = next;
        }
        tail = nullptr;
        count = 0;
    }
};

#endif
