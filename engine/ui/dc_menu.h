/* A list or grid to choose from on the bottom screen, by touch or by buttons. */
#ifndef DC_MENU_H
#define DC_MENU_H

#include <stdbool.h>
#include <stdint.h>

/* The strip of five tabs along the bottom, the same one while playing and in the menus. */
#define TABS_Y 192 /* touches from here down are on the strip */
typedef enum { TAB_NONE = -1, TAB_ACT, TAB_ITEMS, TAB_GEAR, TAB_INFO, TAB_MENU, TAB_COUNT } Tab;
extern const char *const tab_names[TAB_COUNT];
int tab_left(int tab); /* its first column; tab_left(TAB_COUNT) is the end of the last one */
Tab tab_at(int x);     /* x in pixels */

#define MENU_ITEMS 96
#define MENU_NONE (-1)
#define MENU_BACK (-2)
#define MENU_ROWS                                                                                  \
    6                     /* shown at once, two lines of the grid each: big enough to touch, and   \
                           * a long name can use both */
#define MENU_FEW_ROWS 5   /* in a tab, which leaves room for the strip below it, and above help */
#define MENU_FOOTER_Y 208 /* touches from here down: Back on the left, Up and Down on the right */

#define MENU_TAB_FOOTER_Y 176 /* the same in a tab */

#define MENU_CLOSE_X 96 /* what closes a tab ends here */
#define MENU_UP_X 192
#define MENU_DOWN_X 256

typedef struct {
    char title[64];
    const char *label[MENU_ITEMS];
    const char *empty;       /* said when there is nothing to choose; may be NULL */
    const char *const *help; /* for each item, what it does, in two lines below them; may be NULL */
    int count, columns;
    const char *beside_title;
    int beside; /* so many of the last items have a right half of their own, which doesn't scroll */
    int cursor, top; /* top: first row shown */
    Tab tab;         /* the tab it is, or TAB_NONE */
} Menu;

typedef struct {
    int x, y, w;
} Area; /* in letters */

void menu_open(Menu *m, const char *title, int columns);
void menu_add(Menu *m, const char *label);     /* keeps the pointer */
int menu_rows(const Menu *m);                  /* how many fit */
Area menu_area(const Menu *m, int item);       /* w is 0 when it isn't on screen */
void menu_place(Menu *m, int cursor, int top); /* both are brought into range */
bool menu_more_above(const Menu *m);
bool menu_more_below(const Menu *m);

/* pressed holds PAD_ bits; touch is a new touch. Returns an item, MENU_BACK or MENU_NONE. */
int menu_step(Menu *m, uint32_t pressed, bool touch, int x, int y);

#endif
