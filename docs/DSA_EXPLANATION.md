# Data Structures in LudoVerse

All structures are written by hand in `server/dsa/` (no `std::queue/stack/priority_queue`). Each one is *used by the game*.
The project uses **no C++ templates**: every structure is an ordinary class for one concrete data type
(`IntQueue` stores ints, `PlayerLinkedList` stores `Player` objects, and so on). Headers use traditional `#ifndef / #define / #endif` guards.

| Structure | Class(es) | File |
|---|---|---|
| 2D array | `BoardArray` | `BoardArray.h` |
| Circular queue | `TurnQueue` | `TurnQueue.h` |
| Queue | `IntQueue` (+ `IntQueueNode`) | `IntQueue.h` |
| Linked list | `PlayerLinkedList` (+ `PlayerNode`), `ClientLinkedList` (+ `ClientNode`) | `PlayerLinkedList.h`, `ClientLinkedList.h` |
| Stack | `MoveHistoryStack` (+ `MoveNode`, `MoveRecord`) | `MoveHistoryStack.h` |
| Max-heap | `MaxHeap` | `MaxHeap.h` |
| Graph | `Graph` | `Graph.h` |
| Trie (prefix tree) | `NameTrie` (+ `TrieNode`) | `NameTrie.h`, `NameTrie.cpp` |

## A. 2D Array – `BoardArray.h`
*Idea:* a table with rows and columns: `int cells[15][15]`.  *Analogy:* a chessboard / spreadsheet.
*Stores:* code per cell (track, safe, start, home path, yard, centre). Also arrays of track coordinates.
*Operations:* `initialize()` O(R·C), `coordinates(seat, token, progress)` O(1), `isSafeTrack(i)` O(1).
*In the game:* `LudoLogic` asks `isSafeTrack` before captures; `GameManager::boardJson` sends the grid to the browser; the
server turns every token's `progress` into `row/col` with `coordinates`.

## B. Circular Queue – `TurnQueue` in `TurnQueue.h`
*Idea:* array queue whose end connects to its start using `% capacity`. *Analogy:* players sitting round a table.
*Operations:* `enqueue` O(1), `dequeue` O(1), `front` O(1), `rotate` O(1) (dequeue + enqueue), wrap-around via `(front+count)%cap`, `remove(value)` O(n) (take one seat out and keep the order of the others).
*In the game:* `GameRoom::turnQueue` (a `TurnQueue` of ints) holds seats. `advanceTurn()` rotates until it finds a connected player, so
when a player leaves, `removePlayer` calls `turnQueue.remove(seat)` so that seat can never come up again, and 2- or 3-player games work (only existing seats are enqueued). Extra turns simply do not rotate.

## C. Queue – `IntQueue` in `IntQueue.h`
*Idea:* linked FIFO line. *Analogy:* ticket counter line. *Operations:* `enqueue`, `dequeue`, `front` O(1); `removeValue`, `peekAt` O(n).
*In the game:* `GameManager::matchQueue` (matchmaking, stores connection ids). Players leave from the front, so the longest-waiting player is placed
first (and becomes host). `removeValue` removes someone who cancels/disconnects. BFS in `Graph.h` also uses this `IntQueue` (it stores vertex numbers).

## D. Linked List – `PlayerLinkedList` and `ClientLinkedList`
*Idea:* nodes linked by `next` pointers (a node class + a manager class with head and tail pointers). We have two concrete lists with the same logic: `PlayerLinkedList` (nodes hold a `Player`) and `ClientLinkedList` (nodes hold a `ClientInfo`). *Analogy:* a chain / train.
*Operations:* `insertBack/insertFront` O(1); `removeById` / `removeByConnId` / `removeFirstDisconnected` O(n) (handle first, middle and last node); `findById`, `findBySeat`, `findByConnId`, `countConnected` O(n); traversal with `getHead()` and `node->next` O(n).
*In the game:* `GameRoom::players` is a `PlayerLinkedList` (players in a room) and `GameManager::clients` is a `ClientLinkedList` (all connected clients).
Join = insert, leave/disconnect = unlink node; traversal builds the lobby list and the broadcast list.

## E. Stack – `MoveHistoryStack` in `MoveHistoryStack.h`
*Idea:* LIFO linked stack. *Analogy:* pile of plates. *Operations:* `push/pop/peek` O(1), `peekAt(depth)` O(depth).
*In the game:* `GameRoom::history` (a `MoveHistoryStack`) pushes a `MoveRecord` (player, token, dice, from, to, captured) after every valid move.
`toJson` reads from the top downward → "recent moves, newest first" in the history panel. No undo (would break fairness for others).

## F. Max-Heap – `MaxHeap.h`
*Idea:* complete binary tree in an array where parent ≥ children; best entry at index 0. *Analogy:* a tournament pyramid whose champion is at the top.
*Operations:* `insert` O(log n) (sift up), `extractMax` O(log n) (sift down), `peekMax` O(1), `recordResult` O(n) find + O(log n) fix, `topN(k)` copies the heap and extracts k times.
*In the game:* `GameManager::leaderboard`. After each game `recordResult(name, points, won)`; the Leaderboard screen shows `topN(20)` — ordered by extraction, not by a sort function.

## G. Graph – `Graph.h`
*Idea:* vertices + directed edges (adjacency arrays); each edge has an *owner* (−1 = everyone, 0..3 = one player).
*Analogy:* a road map with private roads.
*Vertices (76):* 0–51 track cells, 52–71 home-path cells (5 per colour), 72–75 the four homes.
*Edges:* `i → i+1` around the ring; from each colour's entry cell a private branch into its home path; path cells in a line to home.
*Operations:* `addEdge` O(1), `bfsDistance` O(V+E), `dfsReachable` O(V+E). **Note:** DFS is implemented and unit-tested in `TestDSA`, but the game itself only uses BFS (`bfsDistance`) for move validation.
*In the game:* `LudoLogic::canMove` converts the token's position and target into vertices and accepts the move **only if
`bfsDistance(from, to, player) == dice`**. That proves the route is real and private (a red token can never enter green's path).

## H. Trie – `NameTrie` in `NameTrie.h` / `NameTrie.cpp`
*Idea:* a tree where every node is one character; a name is a path from the root. Names with the same beginning share nodes.
*Analogy:* a dictionary index: open "A", then "Al", then "Ali" – everything under it starts with "Ali".
*Node:* `TrieNode` has 256 child pointers (one per byte, so spaces, digits and non-English letters work), `isEndOfName`, and
`fullName` (the name with its original capitals). The path uses lowercase, so search ignores capital letters.
*Operations:* `insert` O(L) (returns false for duplicates/empty names), `contains` O(L), `findNamesWithPrefix(prefix, max)`
O(P + K): walk down the P prefix characters, then DFS below that node collecting up to `max` names in alphabetical order.
`loadNamesFromFile` / `appendNameToFile` read and append `names.txt` (one name per line; a missing file loads nothing).
*In the game:* `GameManager::playerNames`. At start-up `main.cpp` calls `loadSavedNames("names.txt")`. When a name is
accepted (create/join room, quick match, AI match) it is inserted and, if new, appended to the file. While a player types,
the browser sends `GET_NAME_SUGGESTIONS {prefix}` and the server answers `NAME_SUGGESTIONS {prefix, names}` (max 8).

## Why these choices?
Each structure matches the access pattern: turns go round → circular queue; waiting line → FIFO queue; players join/leave
anywhere → linked list; newest-first events → stack; "who is best?" → heap; "which cells connect?" → graph; fixed grid → 2D array; "names starting with ..." → trie.

## How the AI uses the data structures
`AIPlayer` does not need a new data structure: it reads the **2D board array** (`isSafeTrack`) and calls
`LudoLogic::legalTokens`, which validates every move with the **Graph** (BFS). The AI's turn comes from the **circular
queue**, its move is stored in the **stack** history and its tokens live in the same **linked-list** `Player` node as every
other player. Only humans are inserted into the **max-heap** leaderboard.
