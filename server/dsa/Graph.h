// Graph.h - directed graph (adjacency lists in fixed arrays) with BFS and DFS.
// USED FOR: the Ludo board's movement paths (see LudoLogic.cpp, buildLudoGraph).
// Every track cell / home-path cell is a vertex; "you may step from A to B" is
// an edge. LudoLogic uses BFS to VALIDATE every token move: a move of `dice`
// steps is legal only if the BFS distance between the two cells equals `dice`.
// Each edge has an `owner`: -1 = everybody may use it, 0..3 = only that player
// (that is how each colour gets its private home path).
#ifndef LUDOVERSE_GRAPH_H
#define LUDOVERSE_GRAPH_H
#include "IntQueue.h"

class Graph {
public:
    static const int MAX_VERTICES = 80;
    static const int MAX_EDGES = 4;

private:
    struct Edge { int to; int owner; };
    Edge adj[MAX_VERTICES][MAX_EDGES];
    int edgeCount[MAX_VERTICES];
    int vertexCount;

    static bool allowed(const Edge& e, int player) { return e.owner == -1 || e.owner == player; }

    bool dfsVisit(int v, int target, int player, bool* visited) const {
        if (v == target) return true;
        visited[v] = true;
        for (int i = 0; i < edgeCount[v]; i++) {
            const Edge& e = adj[v][i];
            if (!allowed(e, player) || visited[e.to]) continue;
            if (dfsVisit(e.to, target, player, visited)) return true;
        }
        return false;
    }

public:
    explicit Graph(int vertices = 0) : vertexCount(vertices) {
        for (int i = 0; i < MAX_VERTICES; i++) edgeCount[i] = 0;
    }

    int vertices() const { return vertexCount; }
    int degree(int v) const { return (v >= 0 && v < vertexCount) ? edgeCount[v] : 0; }

    bool addEdge(int from, int to, int owner = -1) {
        if (from < 0 || to < 0 || from >= vertexCount || to >= vertexCount) return false;
        if (edgeCount[from] >= MAX_EDGES) return false;
        adj[from][edgeCount[from]].to = to;
        adj[from][edgeCount[from]].owner = owner;
        edgeCount[from]++;
        return true;
    }

    // BFS: explores level by level using a FIFO Queue, so the first time it
    // reaches `target` it has used the fewest edges. Returns that number of
    // steps, or -1 if unreachable. O(V + E)
    int bfsDistance(int from, int target, int player) const {
        if (from < 0 || target < 0 || from >= vertexCount || target >= vertexCount) return -1;
        int dist[MAX_VERTICES];
        for (int i = 0; i < MAX_VERTICES; i++) dist[i] = -1;
        IntQueue q;
        dist[from] = 0;
        q.enqueue(from);
        int v;
        while (q.dequeue(v)) {
            if (v == target) return dist[v];
            for (int i = 0; i < edgeCount[v]; i++) {
                const Edge& e = adj[v][i];
                if (!allowed(e, player) || dist[e.to] != -1) continue;
                dist[e.to] = dist[v] + 1;
                q.enqueue(e.to);
            }
        }
        return -1;
    }

    // DFS: goes as deep as possible first (recursion = the call stack). O(V + E)
    bool dfsReachable(int from, int target, int player) const {
        if (from < 0 || target < 0 || from >= vertexCount || target >= vertexCount) return false;
        bool visited[MAX_VERTICES];
        for (int i = 0; i < MAX_VERTICES; i++) visited[i] = false;
        return dfsVisit(from, target, player, visited);
    }
};

#endif
