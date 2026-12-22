/* Lists, grids and tabs to choose from. */
#include "dc_menu.h"

#include <stdio.h>
#include <string.h>

#include "dc_grid.h"
#include "dc_limit.h"
#include "dc_pad.h"

#define INSIDE (GRID_COLS - 2) /* a box goes around it */

/* ---- tabs ---- */

const char *const tab_names[TAB_COUNT] = { "Act", "Items", "Gear", "Info", "Menu" };

/* Odd widths for names of 3 and 5 letters, even ones for 4: each name is exactly in the middle. */
int tab_left(int tab)
{
    static const int left[TAB_COUNT + 1] = { 0, 7, 16, 24, 32, GRID_COLS };
    return left[tab];
}

Tab tab_at(int x)
{
    int tab = 0;
    while (tab + 1 < TAB_COUNT && x >= tab_left(tab + 1) * GRID_W) {
        tab++;
    }
    return (Tab)tab;
}

/* ---- menus ---- */

void menu_open(Menu *m, const char *title, int columns)
{
    memset(m, 0, sizeof *m);
    snprintf(m->title, sizeof m->title, "%s", title);
    m->columns = columns;
    m->tab = TAB_NONE;
}

void menu_add(Menu *m, const char *label)
{
    if (m->count < MENU_ITEMS) {
        m->label[m->count++] = label;
    }
}

/* The items that scroll. */
static int listed(const Menu *m) { return m->count - m->beside; }
static int rows(const Menu *m) { return (listed(m) + m->columns - 1) / m->columns; }

int menu_rows(const Menu *m)
{
    return m->tab == TAB_NONE && m->help == NULL ? MENU_ROWS : MENU_FEW_ROWS;
}
bool menu_more_above(const Menu *m) { return m->top > 0; }
bool menu_more_below(const Menu *m) { return m->top + menu_rows(m) < rows(m); }

Area menu_area(const Menu *m, int item)
{
    const int columns = m->beside > 0 ? 2 : m->columns, w = INSIDE / columns;
    const int left = 1 + (INSIDE - w * columns) / 2;
    if (m->beside > 0 && item >= listed(m) && item < m->count) {
        return (Area){ left + w, 1 + (item - listed(m)) * 2, w };
    }
    const int row = item / m->columns - m->top;
    if (item < 0 || item >= m->count || row < 0 || row >= menu_rows(m)) {
        return (Area){ 0, 0, 0 };
    }
    return (Area){ left + item % m->columns * w, 1 + row * 2, w };
}

static int last_top(const Menu *m) { return rows(m) > menu_rows(m) ? rows(m) - menu_rows(m) : 0; }

static void show_cursor(Menu *m)
{
    const int row = m->cursor / m->columns;
    if (m->cursor < listed(m)) {
        m->top = limit(m->top, row - menu_rows(m) + 1, row);
    }
}

void menu_place(Menu *m, int cursor, int top)
{
    m->cursor = m->count > 0 ? limit(cursor, 0, m->count - 1) : 0;
    m->top = limit(top, 0, last_top(m));
    show_cursor(m);
}

/* The cursor stays among the rows shown. */
static void scroll(Menu *m, int by)
{
    m->top = limit(m->top + by, 0, last_top(m));
    if (m->cursor >= listed(m)) {
        return;
    }
    const int row = m->cursor / m->columns, shown = limit(row, m->top, m->top + menu_rows(m) - 1);
    m->cursor = limit(m->cursor + (shown - row) * m->columns, 0, listed(m) - 1);
}

static int touch_menu(Menu *m, int x, int y)
{
    const bool tab = m->tab != TAB_NONE;
    if (y >= (tab ? MENU_TAB_FOOTER_Y : MENU_FOOTER_Y)) {
        if (x < (tab ? MENU_CLOSE_X : MENU_UP_X)) {
            return MENU_BACK;
        }
        if (x >= MENU_UP_X) {
            scroll(m, x < MENU_DOWN_X ? -menu_rows(m) : menu_rows(m));
        }
        return MENU_NONE;
    }
    /* Most labels only fill the first of their two lines, so the touch area sits a little higher.
     */
    const int col = x / GRID_W, row = (y + 4) / GRID_H;
    for (int i = 0; i < m->count; i++) {
        const Area a = menu_area(m, i);
        if (col >= a.x && col < a.x + a.w && row >= a.y && row < a.y + 2) {
            m->cursor = i;
            return i;
        }
    }
    return MENU_NONE;
}

/* Between the scrolling half and the one beside it, on the same row. */
static void cross(Menu *m, uint32_t pressed)
{
    const int first = listed(m);
    if ((pressed & PAD_RIGHT) && m->cursor < first) {
        m->cursor = first + limit(m->cursor - m->top, 0, m->beside - 1);
    } else if ((pressed & PAD_LEFT) && m->cursor >= first && first > 0) {
        m->cursor = limit(m->top + m->cursor - first, 0, first - 1);
    }
}

static void move_cursor(Menu *m, uint32_t pressed)
{
    const bool halves = m->beside > 0, right = halves && m->cursor >= listed(m);
    const int columns = halves ? 1 : m->columns, column = m->cursor % columns;
    const int low = right ? listed(m) : 0, end = halves && !right ? listed(m) : m->count;
    if (halves) {
        cross(m, pressed & (PAD_LEFT | PAD_RIGHT));
    }
    if ((pressed & PAD_UP) && m->cursor - columns >= low) {
        m->cursor -= columns;
    }
    if ((pressed & PAD_DOWN) && m->cursor + columns < end) {
        m->cursor += columns;
    }
    if ((pressed & PAD_LEFT) && column > 0) {
        m->cursor--;
    }
    if ((pressed & PAD_RIGHT) && column < columns - 1 && m->cursor + 1 < end) {
        m->cursor++;
    }
    show_cursor(m);
}

int menu_step(Menu *m, uint32_t pressed, bool touch, int x, int y)
{
    if (touch) {
        return touch_menu(m, x, y);
    }
    if (pressed & PAD_B) {
        return MENU_BACK;
    }
    if (m->count == 0) {
        return MENU_NONE;
    }
    if (pressed & PAD_A) {
        return m->cursor;
    }
    move_cursor(m, pressed);
    return MENU_NONE;
}
