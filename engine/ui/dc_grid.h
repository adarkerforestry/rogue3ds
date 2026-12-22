/* The bottom screen is a terminal of 40 by 15 letters, each 8 by 16 pixels. Everything on it lines
 * up with these squares, like on an old terminal. No 3DS types. */
#ifndef DC_GRID_H
#define DC_GRID_H

#include <stdbool.h>

#define GRID_COLS 40
#define GRID_ROWS 15
#define GRID_W 8
#define GRID_H 16

/* One line of at most width letters, broken at a space where it can be. Returns what is left. */
const char *grid_line(const char *text, int width, char *out);

/* Text with its own line ends, broken to fit, one line after another. Start with { text, false }.
 * What is left of a broken line is set in by set_in. out holds width + 1. False when there are no
 * more. */
typedef struct {
    const char *rest;
    bool broken;
} GridText;
bool grid_next(GridText *t, int width, int set_in, char *out);
int grid_lines(const char *text, int width); /* how many it takes, without setting in */

#endif
