/* Letters, lines and boxes in the squares of the bottom screen's grid. They are put in place first
 * and drawn together. */
#ifndef DC_CELLS_H
#define DC_CELLS_H

#include <stdint.h>

/* The colors of the picture being drawn. Boxes have the color of the dungeon's walls: they're both
 * just lines on the same terminal. */
typedef struct {
    uint32_t bright, dim, accent, background, wall, halo;
    float glow;
} CellLook; /* halo: of bright */
extern CellLook cell_look;

void cells_start(int palette, int symbols, float glow);
void cells_draw(void);

void put_text(int col, int row, uint32_t color, const char *text);
void put_right(int row, uint32_t color, const char *text); /* it ends at the right edge */
void put_repeat(int col, int row, int count, uint32_t color,
                const char *letter); /* for lines and bars */
void put_box(int col, int row, int w, int h);
int put_label(int col, int row, uint32_t color,
              const char *text); /* set into a line; returns the column after it */

/* The chosen thing is in reverse, the way Rogue and its terminal mark things. */
void put_chosen(int col, int row, int w, const char *text);
void reverse_cells(int col, int row, int w); /* what is already there */

#endif
