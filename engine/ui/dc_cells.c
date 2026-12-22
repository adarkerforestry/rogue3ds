/* The bottom screen as a terminal: what is in each square, and drawing all of them. */
#include "dc_cells.h"

#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#include "dc_atlas.h"
#include "dc_gfx.h"
#include "dc_grid.h"
#include "dc_look.h"

CellLook cell_look;

typedef struct {
    uint8_t ch;
    uint32_t color, back; /* back: 0 for none */
    float light;
} Cell;
static Cell cells[GRID_ROWS][GRID_COLS];
static bool typed; /* frames and bars are made of letters, like the map */

/* Text glows too, but has to stay readable, so it gets much less than the dungeon. */
#define TEXT_LIGHT 0.5f
#define LINE_LIGHT 0.9f

void cells_start(int palette, int symbols, float glow)
{
    const uint32_t wall = shade(kind_color(palette, KIND_WALL), 1.0f);
    memset(cells, 0, sizeof cells);
    if (palette
        == PALETTE_NEON) { /* white letters get violet light because white light looks gray */
        cell_look = (CellLook){
            .bright = 0xe4dcffff, .dim = 0x9a86ffff, .accent = 0xff6ad8ff, .halo = 0x8a3cffff
        };
    } else if (palette == PALETTE_KIND || palette == PALETTE_GAME) {
        cell_look = (CellLook){
            .bright = 0xe6e0d4ff, .dim = 0x8c8798ff, .accent = 0xffd848ff, .halo = 0xe6e0d4ff
        };
    } else {
        cell_look = (CellLook){ .bright = shade(kind_color(palette, KIND_MONSTER), 1.0f),
                                .dim = wall,
                                .accent = shade(kind_color(palette, KIND_HERO), 1.0f),
                                .halo = shade(kind_color(palette, KIND_MONSTER), 1.0f) };
    }
    if (palette == PALETTE_RED) { /* red is a dark color: half of it can't be read */
        cell_look.dim = shade(kind_color(palette, KIND_ITEM), 1.0f);
    }
    typed = symbols_are_typed(symbols);
    cell_look.background = scene_background(palette);
    cell_look.wall = wall;
    cell_look.glow = glow;
}

/* All the letters, then all the light. One after the other, each letter would cover a part of the
 * light of the one before, and lines would look chopped up. */
void cells_draw(void)
{
    for (int i = 0; i < GRID_ROWS * GRID_COLS; i++) {
        const Cell *c = &cells[i / GRID_COLS][i % GRID_COLS];
        const float x = (float)(i % GRID_COLS * GRID_W), y = (float)(i / GRID_COLS * GRID_H);
        if (c->back != 0) {
            gfx_box((Rect){ x, y, x + GRID_W, y + GRID_H }, c->back);
        }
        if (c->ch == (uint8_t)BOX_HALF[0]) { /* its empty half looks like the rest of the bar */
            gfx_char(x, y, (uint8_t)BOX_SHADE[0], cell_look.dim);
        }
        gfx_char(x, y, c->ch, c->color);
    }
    for (int i = 0; i < GRID_ROWS * GRID_COLS; i++) {
        const Cell *c = &cells[i / GRID_COLS][i % GRID_COLS];
        gfx_char_light((float)(i % GRID_COLS * GRID_W), (float)(i / GRID_COLS * GRID_H), c->ch,
                       c->color == cell_look.bright ? cell_look.halo : c->color,
                       c->light * cell_look.glow);
    }
}

/* ---- text and lines ---- */

static uint8_t shown_as(char ch)
{
    static const char typewriter[] = "---|--"
                                     "||"
                                     "#=."
                                     "^v"
                                     "#+"; /* in the order of BOX_ */
    const int box = (uint8_t)ch - ATLAS_BOX_FIRST;
    return typed && box >= 0 && box < (int)sizeof typewriter - 1 ? (uint8_t)typewriter[box]
                                                                 : (uint8_t)ch;
}

static void put(int col, int row, uint32_t color, float light, const char *text)
{
    for (; *text && col < GRID_COLS; text++, col++) { /* the empty part of a bar is always dim */
        cells[row][col] =
            (Cell){ shown_as(*text), *text == BOX_SHADE[0] ? cell_look.dim : color, 0, light };
    }
}

static void put_line(int col, int row, const char *letters)
{
    put(col, row, cell_look.wall, LINE_LIGHT, letters);
}

void put_text(int col, int row, uint32_t color, const char *text)
{
    put(col, row, color, TEXT_LIGHT, text);
}
void put_right(int row, uint32_t color, const char *text)
{
    put_text(GRID_COLS - (int)strlen(text), row, color, text);
}

void put_repeat(int col, int row, int count, uint32_t color, const char *letter)
{
    for (int i = 0; i < count; i++) {
        put(col + i, row, color, LINE_LIGHT, letter);
    }
}

void put_box(int col, int row, int w, int h)
{
    const int right = col + w - 1, bottom = row + h - 1;
    put_repeat(col, row, w, cell_look.wall, BOX_LEVEL);
    put_repeat(col, bottom, w, cell_look.wall, BOX_LEVEL);
    for (int y = row + 1; y < bottom; y++) {
        put_line(col, y, BOX_UPRIGHT);
        put_line(right, y, BOX_UPRIGHT);
    }
    put_line(col, row, BOX_TOP_LEFT);
    put_line(right, row, BOX_TOP_RIGHT);
    put_line(col, bottom, BOX_BOTTOM_LEFT);
    put_line(right, bottom, BOX_BOTTOM_RIGHT);
}

int put_label(int col, int row, uint32_t color, const char *text)
{
    char fits[GRID_COLS];
    const int room = GRID_COLS - col - 5;
    const bool whole = (int)strlen(text) <= room;
    const int n =
        snprintf(fits, sizeof fits, " %.*s%s ", whole ? room : room - 2, text, whole ? "" : "..");
    put_line(col, row, BOX_LABEL_LEFT);
    put_text(col + 1, row, color, fits);
    put_line(col + 1 + n, row, BOX_LABEL_RIGHT);
    return col + n + 2;
}

/* ---- in reverse ---- */

static bool is_bar(char ch) { return ch == BOX_FULL[0] || ch == BOX_HALF[0] || ch == BOX_SHADE[0]; }

/* A bar is not in reverse, and neither is the space before it: its full part has the color of the
 * reversed row, and would seem to belong to it. */
void put_chosen(int col, int row, int w, const char *text)
{
    const int length = (int)strlen(text);
    int plain = 0; /* where the bar begins, and what follows it */
    while (plain < length && !is_bar(text[plain])) {
        plain++;
    }
    const int reversed = plain < length ? plain : w;
    put_text(col + 1, row, cell_look.bright, text);
    if (plain < length) {
        put(col + 1 + plain, row, cell_look.accent, LINE_LIGHT, text + plain);
    }
    reverse_cells(col, row, reversed);
}

void reverse_cells(int col, int row, int w)
{
    for (Cell *c = &cells[row][col]; c < &cells[row][col + w]; c++) {
        *c = (Cell){ c->ch, cell_look.background, cell_look.accent, 0.0f };
    }
}
