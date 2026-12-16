# Viva Preparation – LudoVerse

## 1. Introduction
LudoVerse is a real-time multiplayer Ludo game. Browsers (HTML/CSS/JS) connect by WebSocket to a C++ server that owns all game state and rules.

## 2. Objectives
Apply DSA in a real system; practise socket programming and client-server design; build a fully working multiplayer game.

## 3. Architecture in 30 seconds
Browser → WebSocket/TCP → WebSocketServer → GameManager → GameRoom → LudoLogic → DSA. Details: `ARCHITECTURE.md`.

## 4–7. Frontend, backend, WebSockets, TCP
Frontend only displays and sends clicks. Backend validates everything. WebSocket = persistent two-way channel upgraded from HTTP; TCP = reliable ordered byte stream underneath.

## 8–12. Data structures (where / why / operations / complexity)
| Structure | File | Used in | Key operations |
|---|---|---|---|
| 2D array | BoardArray.h | board layout, token coordinates, safe cells | index O(1) |
| Circular queue | TurnQueue.h (`TurnQueue`) | GameRoom turn order | enqueue/dequeue/rotate O(1) |
| Queue | IntQueue.h (`IntQueue`) | matchmaking line, BFS | enqueue/dequeue O(1) |
| Linked list | PlayerLinkedList.h, ClientLinkedList.h | players in a room, connected clients | insert O(1), remove/find O(n) |
| Stack | MoveHistoryStack.h (`MoveHistoryStack`) | move history | push/pop/peek O(1) |
| Max-heap | MaxHeap.h | leaderboard | insert/extract O(log n) |
| Graph | Graph.h | move route validation | BFS/DFS O(V+E) |

Full explanations with analogies: `DSA_EXPLANATION.md`.

## 13–16. Game logic, rooms, synchronisation, validation
See `GAME_RULES.md`, `ARCHITECTURE.md`. Rooms: 4-letter code, LOBBY→PLAYING→FINISHED, host starts when others are ready. Sync: identical GAME_STATE broadcast. Validation: every request checked on the server.

## 17. Challenges
Board geometry, thread safety, hand-written WebSocket protocol, SIGPIPE, consistent rules between server and UI (solved by making the UI display-only).

## 18. Future improvements
Reconnect, database, TLS, bots, chat, spectators.

## Demo script (2 minutes)
1. Start server, open two windows. 2. Create room / join by code. 3. Ready → Start. 4. Roll and move; show both windows update. 5. Capture on a non-star cell. 6. Close one window → other wins. 7. Show leaderboard (heap). 8. Run the tests.

## Viva questions and answers (57)

**Q1. Why C++ for the backend?**  
C++ is fast and gives direct control over memory and sockets, and it is the language of our DSA course, so every data structure is implemented by us instead of hidden inside a framework.

**Q2. What is socket programming?**  
Writing programs that communicate over a network using sockets – endpoints identified by IP address and port. The server does socket, bind, listen, accept, then recv/send; the client connects.

**Q3. What is a WebSocket?**  
A protocol that upgrades an HTTP connection into a permanent two-way channel over TCP. Either side can send messages at any time, so the server can push game updates instantly.

**Q4. Difference between TCP and UDP?**  
TCP is connection-based, reliable and ordered (lost data is resent). UDP is connectionless and faster but may lose or reorder packets. A dice result or move must not be lost, so TCP is right.

**Q5. Why are WebSockets suitable for this project?**  
Games need instant server-to-client updates. Polling with HTTP is slow and wasteful; one open WebSocket delivers each roll and move immediately to all players.

**Q6. How does the browser talk to the C++ server?**  
JavaScript's WebSocket object connects to ws://host:port. The C++ server accepts the TCP connection, completes the WebSocket handshake, then exchanges JSON text frames.

**Q7. What is client-server architecture?**  
Many clients send requests to one central server that holds the data and rules and replies. Here browsers are clients, the C++ program is the server.

**Q8. Why must the server be the single source of truth?**  
A client can be modified by a cheater. If the server rolls dice, validates moves and decides winners, nobody can fake results and all players see the same state.

**Q9. What is a circular queue?**  
A queue stored in a fixed array where the index wraps to 0 after the end using modulo. It reuses space and naturally models repeating order.

**Q10. Why a circular queue for turns?**  
Turn order repeats endlessly: P1→P2→P3→P4→P1. Rotating the queue (dequeue front, enqueue back) is O(1) and wraps automatically.

**Q11. How are disconnected players skipped?**  
advanceTurn() rotates the queue until the front seat belongs to a connected player; disconnected seats are skipped.

**Q12. How does the circular queue handle 2 or 3 players?**  
At game start only seats that have players are enqueued, so the queue has 2–4 elements.

**Q13. What is the Queue used for?**  
The matchmaking line: players who press Find Match wait FIFO; the earliest waiting players are placed in a room first.

**Q14. What is the difference between a queue and a stack?**  
Queue = FIFO (first in, first out); stack = LIFO (last in, first out).

**Q15. How does the linked list manage players?**  
Each player is a node with a next pointer. Join inserts at the tail (O(1) with a tail pointer); leave unlinks the node (head, middle or tail case). Traversal lists players.

**Q16. Why a linked list instead of an array?**  
Players join and leave in any order and the size changes (max 4). Nodes can be added or removed without shifting elements.

**Q17. Explain removing a node from a singly linked list.**  
Walk with prev and cur. If cur is head, move head; else prev->next = cur->next. If cur was the tail, tail = prev. Then delete cur.

**Q18. Why is a stack suitable for move history?**  
The newest move is always on top, so reading from the top gives most recent moves first. Push and peek are O(1).

**Q19. Why no undo?**  
Other players have already seen and reacted to the move; undoing it would break the consistency of a multiplayer game.

**Q20. How does a heap work?**  
A binary tree stored in an array where each parent has a higher score than its children. Insert at the end and sift up; extract the root, move the last element to the root and sift down.

**Q21. Heap complexities?**  
peekMax O(1); insert and extractMax O(log n); building by n inserts O(n log n).

**Q22. Why a heap for the leaderboard?**  
We repeatedly need the best-ranked player; a heap gives it in O(1) and keeps updates cheap at O(log n).

**Q23. How do you read the top 20 without destroying the heap?**  
topN copies the heap and calls extractMax on the copy k times.

**Q24. Why did you use a graph?**  
The board is a network of cells with allowed moves. The graph encodes the ring and each colour's private home path, and BFS validates that a move of N steps is exactly N edges along an allowed route.

**Q25. What is BFS?**  
Breadth-First Search: explore vertices level by level with a queue, so the first time the target is reached is by the fewest edges.

**Q26. BFS vs DFS?**  
BFS uses a queue and finds shortest paths (used for move validation). DFS uses recursion/stack and goes deep first. DFS is implemented and tested in our Graph class (`dfsReachable`), but the game only uses BFS for move validation.

**Q27. How is the 2D array used?**  
int cells[15][15] stores each board cell's type. The server uses it for safe cells and to compute token coordinates, and sends it to the browser, which draws the same grid.

**Q28. How do the server board and frontend board stay consistent?**  
The frontend has no board of its own. It draws the grid received in CONNECTED and places tokens at the row/col sent by the server.

**Q29. How are players synchronised?**  
After every accepted action the server broadcasts the same GAME_STATE JSON to every connected player in the room, and clients just render it.

**Q30. What happens if a player disconnects?**  
The server notices the closed socket, marks the player as left (tokens stay), the circular queue skips them, others get PLAYER_LEFT. If only one player remains, they win. In the lobby the node is removed instead.

**Q31. How does the server prevent invalid moves?**  
Every request is checked: player in room, game running, correct turn, dice rolled and move pending, token exists, move legal (yard needs 6, exact roll, BFS route valid). Otherwise an ERROR is returned and state is unchanged.

**Q32. How do you avoid data races?**  
Every client has a thread but all game logic runs inside one mutex (gameManagerMutex). A second mutex (connectedClientsMutex) guards the client list and every socket send, so frames do not interleave.

**Q33. What is a mutex?**  
A lock that lets only one thread run a protected section at a time.

**Q34. What is JSON and why use it?**  
A simple text format for objects/arrays. Both JavaScript and C++ can read/write it, and it is easy to debug.

**Q35. How is the room code generated?**  
4 random letters (no I or O), regenerated until no existing room uses it.

**Q36. What are the Ludo rules about extra turns?**  
Extra roll for a 6, a capture, or a token reaching home; three 6s in a row lose the turn; no legal move passes the turn.

**Q37. How does a token's progress number work?**  
0 = yard, 1–51 track, 52–56 home path, 57 home. Track index = (seat×13 + progress − 1) mod 52.

**Q38. How is capture implemented?**  
After a move onto a track cell that is not safe, the server checks every opponent token; those on the same cell get progress 0.

**Q39. What is the time complexity of validating a move?**  
BFS on a 76-vertex graph with ≤2 edges each, so effectively constant; overall O(V+E) with tiny V.

**Q40. What challenges did you face?**  
Mapping a 15×15 board to a 52-cell loop with diagonal corner turns; keeping capture/safe rules consistent; thread safety; WebSocket handshake and framing; SIGPIPE on closed sockets.

**Q41. How is the project tested?**  
TestDSA (structures), TestLudoLogic (rules and rooms), TestGameManager (protocol + full random games to a winner for 2/3/4 players), TestNetwork (real TCP clients), plus a browser run with two windows.

**Q42. What future improvements are possible?**  
Reconnect with a session token, accounts + database for persistent leaderboard, spectators, TLS/WSS, AI bots, chat, saved games.

**Q43. Why not use std::queue / std::stack / std::priority_queue?**  
The goal of the project is to implement and understand the structures ourselves.

**Q44. Why are there separate classes like IntQueue, PlayerLinkedList and ClientLinkedList instead of one generic class?**  
The project does not use C++ templates. Each data structure is a normal class for one concrete data type: IntQueue stores ints, PlayerLinkedList stores Player objects, ClientLinkedList stores ClientInfo objects and MoveHistoryStack stores MoveRecord objects. The logic (nodes, head/tail pointers, insert, remove) is the same as in the textbook versions.

**Q45. How do you guard a header file against being included twice?**  
With `#ifndef LUDOVERSE_NAME_H`, `#define LUDOVERSE_NAME_H` at the top and `#endif` at the bottom. The first include defines the macro; later includes skip the file.


**Q46. What is the Play with AI mode?**  
The human plays against 1 to 3 computer players called "Ludo AI". The AI is written in C++ inside the same server. It is a rule-based player (no machine learning, no LLM, no internet).

**Q47. How does the AI know it is its turn?**  
The turn comes from the same circular queue as for humans. Every 100 ms the server's tick thread calls GameManager::onTick. For every room with an AI it checks GameRoom::currentIsAI() - if the current seat belongs to an AI player and the game is PLAYING, the AI may act.

**Q48. How does the AI choose a move?**  
It asks LudoLogic::legalTokens for the legal tokens, gives every legal move a score and plays the highest. Reaching home +1000, capture +500, entering the home path +150, safe square +100, leaving the yard +80, plus the new progress; minus 40 for each opponent that could capture the token afterwards, plus 60 for escaping danger. Ties go to the lowest token number, so it is deterministic.

**Q49. Can the AI cheat or make an illegal move?**  
No. The AI only returns a token number. The server rolls its dice with the normal dice function and plays the move with the normal GameRoom::moveToken, which validates it again (BFS graph check, exact roll, turn check). The browser never moves AI tokens.

**Q50. How is the AI delay done without freezing the server?**  
No sleep() is used for the game. When the AI's turn starts, the room stores a due time (now + 900 ms). The tick thread only checks the clock every 100 ms; when the time has passed the AI does one step. Only the helper tick thread sleeps, so other rooms and clients are never blocked.

**Q51. How do you make sure the AI cannot act twice or after the game ended?**  
All the data is checked again on every tick: the game must be PLAYING and the current player must be an AI. The due-time is cleared after each action, at game start and at reset. So an old action can never run; the AI does exactly one step per delay.

**Q52. What happens when the AI rolls a number but cannot move?**  
GameRoom::rollDice sees that there is no legal move and passes the turn automatically, exactly as for humans. A six, a capture or a token reaching home gives the AI another turn.

**Q53. What was the bug when a player left?**  
GameRoom::removePlayer only set connected = false. The player's tokens stayed in the game state and were still sent in GAME_STATE, so all browsers kept drawing them. The frontend only draws what the server sends, so the fix had to be on the server.

**Q54. How did you fix it?**  
On leaving during a game: mark the player disconnected, set all four tokens to -1 (removed), remove the seat from the circular turn queue with TurnQueue::remove, clear a pending roll if it was their turn, and end the game if only one player is left. GAME_STATE then sends no tokens for that player, so every browser removes them.

**Q55. Why is leaving by button and a lost connection handled in the same way?**  
Both end in GameManager::doLeaveRoom, which calls GameRoom::removePlayer. The function returns immediately if the player is already gone, so calling it twice does nothing.

**Q56. How does TurnQueue::remove work?**  
It dequeues every element once and enqueues it again unless it is the value to remove. The order of the other elements and the front stay the same. O(n), with n at most 4.

**Q57. Why do .cpp files have 'using namespace std;' but headers do not?**  
In a .cpp file the directive only affects that file, which keeps the code short (cout, string). In a header it would force the directive on every file that includes it, so headers always write std::string, std::vector and so on.
