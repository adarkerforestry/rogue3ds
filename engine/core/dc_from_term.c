#include "dc_from_term.h"

#include <stdio.h>
#include <string.h>

#include "curses.h"

const char *term_row(int y)
{
    static char row[DC_TERMINAL_LIMIT + 1];
    int n = 0;
    if (curscr != NULL && y >= 0 && y < LINES) {
        for (int x = 0; x < COLS; x++) {
            row[x] = (char)(curscr->cell[y][x] & DC_GLYPH_MASK);
            if (row[x] != ' ' && row[x] != '\0') {
                n = x + 1;
            } else {
                row[x] = ' ';
            }
        }
    }
    row[n] = '\0';
    return row;
}

bool term_row_has(int y, const char *text) { return strstr(term_row(y), text) != NULL; }

int term_row_of(const char *text)
{
    for (int y = 0; y < LINES; y++) {
        if (term_row_has(y, text)) {
            return y;
        }
    }
    return -1;
}

int term_cursor_row(void) { return stdscr != NULL ? stdscr->_cury : 0; }

Ask term_ask(int y, const Prompt *prompts, Ask otherwise)
{
    const char *row = term_row(y);
    for (; prompts->text != NULL; prompts++) {
        if (strstr(row, prompts->text) != NULL) {
            return prompts->ask;
        }
    }
    return otherwise;
}

static void see(Map *m, int x, int y, DcCell seen, const TermPart *part)
{
    const uint8_t ch = (uint8_t)(seen & DC_GLYPH_MASK);
    if (!map_has(m, x, y) || (part->only_found && ch <= ' ')) {
        return;
    }
    MapCell *cell = map_at(m, x, y);
    if (!part->stands(ch)) {
        cell->under = 0;
    } else if (cell->ch > ' ' && !part->stands(cell->ch)) {
        cell->under = cell->ch;
    }
    if (ch == part->hero) {
        m->hero_x = x;
        m->hero_y = y;
    }
    cell->ch = ch;
    cell->lit = (seen & DC_STANDOUT) != 0;
    cell->color = seen & DC_COLOR_FLAG ? (uint8_t)((seen >> DC_FOREGROUND_SHIFT & 15) + 1) : 0;
}

void term_map(Map *m, const TermPart *part, int to_x, int to_y)
{
    if (curscr == NULL) {
        return;
    }
    if (!part->only_found) {
        m->hero_x = m->hero_y = -1;
    }
    for (int y = 0; y < part->height && part->row + y < LINES; y++) {
        for (int x = 0; x < part->width && part->col + x < COLS; x++) {
            see(m, to_x + x, to_y + y, curscr->cell[part->row + y][part->col + x], part);
        }
    }
}

void term_page(View *v, int from, int to, const char *unwanted)
{
    size_t n = 0;
    bool gap = false;
    v->page[0] = '\0';
    for (int y = from; y <= to; y++) {
        const char *row = term_row(y);
        if (strstr(row, unwanted) != NULL) {
            continue;
        }
        if (row[0] == '\0') {
            gap = n > 0;
            continue;
        }
        const int length = snprintf(v->page + n, sizeof v->page - n, "%s%s%s", n > 0 ? "\n" : "",
                                    gap ? "\n" : "", row);
        if (n + (size_t)length >= sizeof v->page) {
            return;
        }
        n += (size_t)length;
        gap = false;
    }
}

