/* The three pictures of the bottom screen: playing, a menu, and a text. */
#include "dc_bottom.h"

#include <stdio.h>
#include <string.h>

#include "dc_atlas.h"
#include "dc_cells.h"
#include "dc_gfx.h"
#include "dc_grid.h"
#include "dc_limit.h"
#include "dc_look.h"

/* Rows of the grid while playing. */
enum { ROW_MESSAGE = 0, ROW_RULE = 2, ROW_MAP = 3, ROW_HEALTH = 10, ROW_STATS = 11, ROW_TABS = 12 };
#define SIDE_COL 34 /* what stands beside a narrow map */

static uint32_t color_of(const PlayLook *p, Kind kind)
{
    return shade(kind_color(p->palette, kind), 1.0f);
}

static void draw_arrows(int row, bool above, bool below)
{
    if (above) {
        put_label(MENU_UP_X / GRID_W, row, cell_look.accent, BOX_UP);
    }
    if (below) {
        put_label(MENU_DOWN_X / GRID_W, row, cell_look.accent, BOX_DOWN);
    }
}

static void finish(void)
{
    cells_draw();
    gfx_draw_bottom(cell_look.background);
}

/* ---- playing ---- */

/* A name, a bar and the numbers. */
static void draw_bar(int row, int width, const Bar *b, const PlayLook *p)
{
    char numbers[32];
    const bool health = b->good == KIND_NONE, low = health && b->value * 3 <= b->most;
    const uint32_t color = color_of(p, !health ? b->good : low ? KIND_MONSTER : KIND_STAIRS);
    const int halves =
        (2 * width * limit(b->value, 0, b->most) + b->most - 1) / b->most; /* 1 is never empty */
    const int col = (int)strlen(b->label) + 1;
    put_text(0, row, cell_look.dim, b->label);
    put_repeat(col, row, width, cell_look.dim, BOX_SHADE);
    put_repeat(col, row, halves / 2, color, BOX_FULL);
    put_repeat(col + halves / 2, row, halves % 2, color, BOX_HALF);
    snprintf(numbers, sizeof numbers, "%d(%d)", b->value, b->most);
    put_text(col + width + 1, row, low ? cell_look.accent : cell_look.bright, numbers);
}

/* From the right, the most urgent first, as many as there is room for. */
static void draw_badges(const View *v, int from)
{
    int right = GRID_COLS - 2;
    for (int i = 0; i < BADGE_MAX && v->badge[i][0] != '\0'; i++) {
        right -= (int)strlen(v->badge[i]) + 4;
        if (right < from) {
            return;
        }
        put_label(right, ROW_RULE, cell_look.accent, v->badge[i]);
    }
}

/* The line between the messages and the map. The choice of map leaves room for one badge. */
static void draw_rule(const View *v, const PlayLook *p, bool toggle)
{
    put_repeat(0, ROW_RULE, GRID_COLS, cell_look.wall, BOX_LEVEL);
    const int end = put_label(toggle ? 1 : 2, ROW_RULE, cell_look.bright, v->place);
    if (!toggle) {
        draw_badges(v, end);
        return;
    }
    if (v->badge[0][0] != '\0') {
        put_label(end < 14 ? 14 : end, ROW_RULE, cell_look.accent, v->badge[0]);
    }
    put_text(p->whole ? MAP_TOGGLE_COL : MAP_TOGGLE_COL + 1, ROW_RULE, cell_look.accent,
             p->whole ? "[Panel]" : "[Map]");
}

static void draw_status(const View *v, const PlayLook *p, int width)
{
    if (v->bar[0].most > 0) {
        draw_bar(ROW_HEALTH, width, &v->bar[0], p);
    }
    if (v->bar[1].most > 0) {
        draw_bar(ROW_STATS, 8, &v->bar[1], p);
    } else {
        put_text(0, ROW_STATS, cell_look.dim, v->left);
    }
    put_right(ROW_HEALTH, color_of(p, KIND_GOLD), v->right[0]);
    put_right(ROW_STATS, cell_look.dim, v->right[1]);
}

/* The five tabs, with the open one in reverse. */
static void draw_strip(Tab open)
{
    for (int tab = 0; tab < TAB_COUNT; tab++) {
        const int left = tab_left(tab), w = tab_left(tab + 1) - left,
                  n = (int)strlen(tab_names[tab]);
        put_box(left, ROW_TABS, w, 3);
        put_text(left + (w - n) / 2, ROW_TABS + 1, cell_look.bright, tab_names[tab]);
        if (tab == (int)open) {
            reverse_cells(left + 1, ROW_TABS + 1, w - 2);
        }
    }
}

/* Boxes side by side along the bottom, one for each part of text between |. */
static void draw_answers(const char *parts)
{
    char name[GRID_COLS + 1];
    int count = 1;
    for (const char *c = parts; *c; c++) {
        count += *c == '|';
    }
    for (int i = 0; i < count; i++) {
        const int n = (int)strcspn(parts, "|"), from = GRID_COLS * i / count,
                  to = GRID_COLS * (i + 1) / count;
        /* A letter less where that puts the words exactly in the middle. */
        const int odd = (to - from - n) % 2 != 0, left = from + (odd && i + 1 == count),
                  w = to - from - odd;
        snprintf(name, sizeof name, "%.*s", n, parts);
        put_box(left, ROW_TABS, w, 3);
        put_text(left + (w - n) / 2, ROW_TABS + 1, cell_look.accent, name);
        parts += n + (parts[n] == '|');
    }
}

void bottom_play(const View *v, const char *message, const char *hint, bool tabs, const PlayLook *p)
{
    char line[GRID_COLS + 1];
    const bool toggle = !minimap_fits(&v->map), beside = toggle && v->side[0][0] != '\0';
    cells_start(p->palette, p->symbols, p->glow);
    for (int row = ROW_MESSAGE; row < ROW_RULE; row++) {
        message = grid_line(message, GRID_COLS, line);
        put_text(0, row, cell_look.bright, line);
    }
    draw_rule(v, p, toggle);
    draw_status(v, p, toggle ? 12 : 14);
    for (int i = 0; i < SIDE_MAX && beside && !p->whole; i++) {
        put_text(SIDE_COL, ROW_MAP + i, cell_look.dim, v->side[i]);
    }
    if (tabs) {
        draw_strip(TAB_NONE);
    } else if (hint[0] != '\0') {
        draw_answers(hint);
    }
    cells_draw();
    minimap_draw(&v->map, p, beside);
    gfx_draw_bottom(cell_look.background);
}

/* ---- a menu ---- */

static void draw_items(const Menu *m)
{
    char line[GRID_COLS + 1];
    for (int i = 0; i < m->count; i++) {
        const Area a = menu_area(m, i);
        GridText t = { a.w > 0 ? m->label[i] : "", false };
        for (int row = a.y; row < a.y + 2 && grid_next(&t, a.w - 2, 2, line); row++) {
            if (i == m->cursor) {
                put_chosen(a.x, row, a.w, line);
            } else {
                put_text(a.x + 1, row, cell_look.bright, line);
            }
        }
    }
}

static void draw_help(const char *help)
{
    char line[GRID_COLS + 1];
    GridText t = { help, false };
    for (int row = 2 * MENU_FEW_ROWS + 2; grid_next(&t, GRID_COLS - 4, 0, line); row++) {
        put_text(2, row, cell_look.dim, line);
    }
}

static void draw_empty(const Menu *m)
{
    char line[GRID_COLS + 1];
    const int width = m->beside > 0 ? (GRID_COLS - 2) / 2 - 2 : GRID_COLS - 4;
    GridText t = { m->empty, false };
    for (int row = 1; grid_next(&t, width, 0, line); row++) {
        put_text(2, row, cell_look.dim, line);
    }
}

void bottom_menu(const Menu *m, bool can_go_back, const char *note, const PlayLook *p)
{
    const int height = m->tab == TAB_NONE ? GRID_ROWS : ROW_TABS, foot = height - 1;
    cells_start(p->palette, p->symbols, p->glow);
    put_box(0, 0, GRID_COLS, height);
    put_label(2, 0, cell_look.accent, m->title);
    if (m->beside > 0) {
        put_label(GRID_COLS / 2, 0, cell_look.accent, m->beside_title);
    }
    draw_items(m);
    if (m->help != NULL) {
        draw_help(m->help[m->cursor]);
    }
    if (m->count == m->beside && m->empty != NULL) {
        draw_empty(m);
    }
    if (m->tab != TAB_NONE) {
        draw_strip(m->tab);
        put_label(put_label(1, foot, cell_look.dim, "B Close"), foot, cell_look.dim, "L/R Tabs");
    } else if (can_go_back || note[0] != '\0') {
        put_label(1, foot, cell_look.dim, can_go_back ? "B Back" : note);
    }
    draw_arrows(foot, menu_more_above(m), menu_more_below(m));
    finish();
}

/* ---- a text ---- */

void bottom_text(const TextPage *t, const PlayLook *p)
{
    enum { FOOT = GRID_ROWS - 1 };
    char line[TEXT_COLS + 1];
    cells_start(p->palette, p->symbols, p->glow);
    put_box(0, 0, GRID_COLS, GRID_ROWS);
    put_label(2, 0, cell_look.accent, t->title);
    GridText rest = { t->body, false };
    for (int n = 0; n < t->top + TEXT_ROWS && grid_next(&rest, TEXT_COLS, 0, line); n++) {
        if (n >= t->top) {
            put_text(2, 1 + n - t->top, cell_look.bright, line);
        }
    }
    const int after = t->leave[0] != '\0' ? put_label(1, FOOT, cell_look.dim, t->leave) : 1;
    if (t->where[0] != '\0') {
        put_label(after, FOOT, cell_look.dim, t->where);
    }
    draw_arrows(FOOT, t->top > 0, *rest.rest != '\0');
    finish();
}
