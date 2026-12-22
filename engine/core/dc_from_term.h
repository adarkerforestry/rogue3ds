/* For games that draw on a terminal: reads parts of a View from the screen they made. On the game's
 * thread. Good for a first version of a port; what the game keeps in its variables is better read
 * from there. */
#ifndef DC_FROM_TERM_H
#define DC_FROM_TERM_H

#include "dc_view.h"

const char *term_row(int y); /* without its trailing spaces; good until the next call */
bool term_row_has(int y, const char *text);
int term_row_of(const char *text); /* the first row that has it, or -1 */
int term_cursor_row(void);

/* Which question the text on row y is, from a table that ends with a NULL; `otherwise` when none
 * fits. */
typedef struct {
    const char *text;
    Ask ask;
} Prompt;
Ask term_ask(int y, const Prompt *prompts, Ask otherwise);

typedef struct {
    int col, row, width, height;
    int hero; /* the player's symbol */
    bool (*stands)(
        int ch); /* whether it moves about: the hero and monsters. They hide what is under them */
    bool only_found; /* for a page with only what magic has found: its blanks leave the map alone */
} TermPart;
/* Copies that part of the screen to a place on the map. Colors come along. */
void term_map(Map *m, const TermPart *part, int to_x, int to_y);

/* The whole screen as a page, from row `from` to row `to`, without blank edges. Rows with
 * `unwanted` in them, the "press space" ones, are left out. */
void term_page(View *v, int from, int to, const char *unwanted);

/* Rows like "a) some food" become a list. How many there were. */

#endif
