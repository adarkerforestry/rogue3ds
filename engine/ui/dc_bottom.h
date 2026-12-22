/* Everything on the bottom screen. */
#ifndef DC_BOTTOM_H
#define DC_BOTTOM_H

#include <stdbool.h>

#include "dc_menu.h"
#include "dc_minimap.h"
#include "dc_view.h"

/* The level, the bars, and below them the tabs, or the answers to a question with | between them.
 */
void bottom_play(const View *v, const char *message, const char *hint, bool tabs,
                 const PlayLook *p);
#define MAP_TOGGLE_COL                                                                             \
    32 /* where to choose between a part of the level and all of it, on the grid's row */
#define MAP_TOGGLE_ROW 2 /* MAP_TOGGLE_ROW */

/* note: said in place of "B Back" when there is nothing to go back to. */
void bottom_menu(const Menu *m, bool can_go_back, const char *note, const PlayLook *p);

#define TEXT_COLS 36
#define TEXT_ROWS 12
typedef struct {
    const char *title, *body;
    int top;                   /* the first line shown */
    const char *leave, *where; /* at the bottom: what leaves it, and which page it is */
} TextPage;
void bottom_text(const TextPage *t, const PlayLook *p);

#endif
