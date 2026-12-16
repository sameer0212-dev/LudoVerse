// Token.h - constants that describe a token's journey.
// A token's state is ONE number called `progress`:
//    0        = still in the yard
//    1..51    = on the shared main track (1 = the owner's start cell)
//    52..56   = on the owner's private home path
//    57       = reached home (finished)
//   -1        = REMOVED: the owner left the game, the token is not on the board at all
// So a token needs 56 steps in total to go from the start cell to home.
#ifndef LUDOVERSE_TOKEN_H
#define LUDOVERSE_TOKEN_H

const int TOKENS_PER_PLAYER = 4;
const int MAX_PLAYERS = 4;
const int PROGRESS_YARD = 0;
const int PROGRESS_START = 1;
const int PROGRESS_LAST_TRACK = 51;
const int PROGRESS_HOME = 57;
const int PROGRESS_REMOVED = -1;
const char* const COLOR_NAMES[4] = {"red", "green", "yellow", "blue"};

#endif
