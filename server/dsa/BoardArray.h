// BoardArray.h - the Ludo board stored in a 2D array: int cells[15][15].
// The SERVER owns this array. It is sent to the browser once (in the CONNECTED
// message) and the frontend only DRAWS it, so there is a single board truth.
//
// Cell codes stored in cells[row][col]:
//   0  = unused/blank          1  = normal track cell      2 = safe (star) track cell
//   10+s = home-path cell of player s   20+s = yard (outer) of player s
//   25+s = yard (inner)        30 = centre (home) area     40+s = start cell of player s (safe)
#ifndef LUDOVERSE_BOARDARRAY_H
#define LUDOVERSE_BOARDARRAY_H

class BoardArray {
public:
    static const int SIZE = 15;
    static const int TRACK_LEN = 52;
    static const int HOME_PATH_LEN = 5;

    static const int BLANK = 0, TRACK = 1, SAFE = 2, HOME_PATH = 10, YARD_OUTER = 20,
                     YARD_INNER = 25, CENTER = 30, START = 40;

    int cells[SIZE][SIZE];

    // Coordinates (row, col) used to place tokens on screen.
    int trackRow[TRACK_LEN], trackCol[TRACK_LEN];       // 52 main-track cells, clockwise
    int pathRow[4][HOME_PATH_LEN], pathCol[4][HOME_PATH_LEN];
    int yardRow[4][4], yardCol[4][4];
    int homeRow[4], homeCol[4];
    bool safeTrack[TRACK_LEN];

    BoardArray() { initialize(); }

    static int startIndex(int seat) { return seat * 13; }  // track index where seat enters

    // Fill the whole array. Called once by the constructor. O(15*15)
    void initialize() {
        for (int r = 0; r < SIZE; r++)
            for (int c = 0; c < SIZE; c++) cells[r][c] = BLANK;

        // Track coordinates, clockwise, index 0 = Red's start cell.
        int i = 0;
        for (int c = 1; c <= 5; c++) setTrack(i++, 6, c);
        for (int r = 5; r >= 0; r--) setTrack(i++, r, 6);
        setTrack(i++, 0, 7); setTrack(i++, 0, 8);
        for (int r = 1; r <= 5; r++) setTrack(i++, r, 8);
        for (int c = 9; c <= 14; c++) setTrack(i++, 6, c);
        setTrack(i++, 7, 14); setTrack(i++, 8, 14);
        for (int c = 13; c >= 9; c--) setTrack(i++, 8, c);
        for (int r = 9; r <= 14; r++) setTrack(i++, r, 8);
        setTrack(i++, 14, 7); setTrack(i++, 14, 6);
        for (int r = 13; r >= 9; r--) setTrack(i++, r, 6);
        for (int c = 5; c >= 0; c--) setTrack(i++, 8, c);
        setTrack(i++, 7, 0); setTrack(i++, 6, 0);   // i is now 52

        // Safe cells: each start cell and the "star" cell 8 steps after it.
        for (int i2 = 0; i2 < TRACK_LEN; i2++) safeTrack[i2] = false;
        for (int s = 0; s < 4; s++) {
            int st = startIndex(s);
            safeTrack[st] = true;
            safeTrack[(st + 8) % TRACK_LEN] = true;
            cells[trackRow[st]][trackCol[st]] = START + s;
            int star = (st + 8) % TRACK_LEN;
            cells[trackRow[star]][trackCol[star]] = SAFE;
        }

        // Home paths (5 cells each) leading to the centre.
        for (int k = 0; k < HOME_PATH_LEN; k++) {
            setPath(0, k, 7, 1 + k);    // Red    : row 7, left  -> right
            setPath(1, k, 1 + k, 7);    // Green  : col 7, top   -> down
            setPath(2, k, 7, 13 - k);   // Yellow : row 7, right -> left
            setPath(3, k, 13 - k, 7);   // Blue   : col 7, bottom-> up
        }

        // Yards: 6x6 corner blocks (outer colour + inner square) and token slots.
        int blockRow[4] = {0, 0, 9, 9}, blockCol[4] = {0, 9, 9, 0};
        for (int s = 0; s < 4; s++) {
            for (int r = 0; r < 6; r++)
                for (int c = 0; c < 6; c++) {
                    bool inner = (r >= 1 && r <= 4 && c >= 1 && c <= 4);
                    cells[blockRow[s] + r][blockCol[s] + c] = (inner ? YARD_INNER : YARD_OUTER) + s;
                }
            int baseR = blockRow[s] + 2, baseC = blockCol[s] + 2;
            for (int t = 0; t < 4; t++) {
                yardRow[s][t] = baseR + t / 2;
                yardCol[s][t] = baseC + t % 2;
            }
        }

        // Centre 3x3 area and each colour's finishing cell inside it.
        for (int r = 6; r <= 8; r++)
            for (int c = 6; c <= 8; c++) cells[r][c] = CENTER;
        homeRow[0] = 7; homeCol[0] = 6;
        homeRow[1] = 6; homeCol[1] = 7;
        homeRow[2] = 7; homeCol[2] = 8;
        homeRow[3] = 8; homeCol[3] = 7;
    }

    bool isSafeTrack(int trackIdx) const {
        return trackIdx >= 0 && trackIdx < TRACK_LEN && safeTrack[trackIdx];
    }

    // Where should a token with this `progress` be drawn? (progress: 0 = yard,
    // 1..51 = track, 52..56 = home path, 57 = home). Returns false if invalid.
    bool coordinates(int seat, int tokenId, int progress, int& row, int& col) const {
        if (seat < 0 || seat > 3 || tokenId < 0 || tokenId > 3) return false;
        if (progress == 0) { row = yardRow[seat][tokenId]; col = yardCol[seat][tokenId]; return true; }
        if (progress >= 1 && progress <= 51) {
            int idx = (startIndex(seat) + progress - 1) % TRACK_LEN;
            row = trackRow[idx]; col = trackCol[idx]; return true;
        }
        if (progress >= 52 && progress <= 56) {
            row = pathRow[seat][progress - 52]; col = pathCol[seat][progress - 52]; return true;
        }
        if (progress == 57) { row = homeRow[seat]; col = homeCol[seat]; return true; }
        return false;
    }

private:
    void setTrack(int idx, int r, int c) {
        trackRow[idx] = r; trackCol[idx] = c;
        cells[r][c] = TRACK;
    }
    void setPath(int seat, int k, int r, int c) {
        pathRow[seat][k] = r; pathCol[seat][k] = c;
        cells[r][c] = HOME_PATH + seat;
    }
};

#endif
