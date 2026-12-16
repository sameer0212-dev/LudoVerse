# LudoVerse – Game Rules (the exact rules the server enforces)

| Topic | Rule |
|---|---|
| Players | 2–4. Colours: Red (seat 0), Green (1), Yellow (2), Blue (3). Each has 4 tokens. |
| Turn order | Seats go round in a **circular queue**. Disconnected players are skipped. |
| Dice | Rolled by the **server** (1–6). Only the current player may roll, and only once until a token is moved. |
| Leaving the yard | Needs a **6**. The token goes to the player's start cell. |
| Movement | Exactly the dice value, clockwise, along the shared 52-cell track. |
| Home path | After 51 cells a token turns into its own 5-cell coloured path, then the centre. A token needs **56 steps** from start cell to home. |
| Exact roll | A token cannot overshoot home; the roll must fit exactly. |
| Capture | Landing on a cell holding opponent token(s) sends them back to their yards. |
| Safe cells | The 4 start cells and the 4 star cells: **no capture** there. Home-path cells are private, so they are always safe. |
| Extra turn | Rolling a **6**, making a **capture**, or getting a token **home** gives another roll. |
| Three sixes | A third 6 in a row **loses the turn** (no move). |
| No legal move | The turn passes automatically. |
| Winning | First player with all 4 tokens home wins and the game ends. |
| Leave / disconnect | During a game the player is marked "left", **all four tokens are removed from the board** (state `-1`), the seat is removed from the turn queue and, if it was their turn, the next player continues. If only one player remains, they win. A player who left scores no home-token points. |
| Play with AI | 1 human + 1–3 computer players ("Ludo AI"). They follow exactly the same rules; the server rolls their dice and validates their moves. |
| Points | Winner +50; every player +10 per token that reached home. Stored in the heap leaderboard by player name. |

## Token position numbers (`progress`)
`0` yard · `1…51` shared track (1 = own start cell) · `52…56` home path · `57` home · `-1` removed (the owner left the game).
Track cell index = `(startIndex + progress − 1) mod 52`, with `startIndex = seat × 13`.
