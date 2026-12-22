#include "curses.h"
#include "dc_terminal.h"

#include <stdlib.h>
#include <string.h>

WINDOW *stdscr, *curscr;
static bool ended, keeping;
static WINDOW *windows;
static int rows_on_screen = DC_DEFAULT_ROWS;
static int cols_on_screen = DC_DEFAULT_COLS;

bool dc_term_configure(int rows, int cols)
{
    if (windows != NULL || rows <= 0 || rows > DC_TERMINAL_LIMIT || cols <= 0
        || cols > DC_TERMINAL_LIMIT) {
        return false;
    }
    rows_on_screen = rows;
    cols_on_screen = cols;
    return true;
}

int dc_term_rows(void) { return rows_on_screen; }
int dc_term_cols(void) { return cols_on_screen; }

static void mark(WINDOW *w, int y, int from, int to)
{
    if (y < 0 || y >= w->rows || w->cols <= 0) {
        return;
    }
    if (from < 0) {
        from = 0;
    }
    if (to >= w->cols) {
        to = w->cols - 1;
    }
    if (from > to) {
        return;
    }
    if (w->dirty_from[y] < 0 || from < w->dirty_from[y]) {
        w->dirty_from[y] = (short)from;
    }
    if (to > w->dirty_to[y]) {
        w->dirty_to[y] = (short)to;
    }
}

static void mark_clean(WINDOW *w, int y) { w->dirty_from[y] = w->dirty_to[y] = -1; }

static void blank(WINDOW *w, int y, int from)
{
    for (int x = from; x < w->cols; x++) {
        w->cell[y][x] = ' ';
    }
    mark(w, y, from, w->cols - 1);
}

static WINDOW *make_window(WINDOW *parent, int rows, int cols, int top, int left)
{
    int base_y = parent ? parent->top : 0;
    int base_x = parent ? parent->left : 0;
    int limit_y = base_y + (parent ? parent->rows : LINES);
    int limit_x = base_x + (parent ? parent->cols : COLS);
    if (top < base_y || top >= limit_y || left < base_x || left >= limit_x) {
        return NULL;
    }
    if (rows == 0) {
        rows = limit_y - top;
    }
    if (cols == 0) {
        cols = limit_x - left;
    }
    if (rows <= 0 || cols <= 0 || rows > limit_y - top || cols > limit_x - left) {
        return NULL;
    }

    WINDOW *w = calloc(1, sizeof *w);
    if (w == NULL) {
        return NULL;
    }
    if (parent == NULL) {
        w->owned = malloc((size_t)rows * (size_t)cols * sizeof *w->owned);
        if (w->owned == NULL) {
            free(w);
            return NULL;
        }
    }
    w->rows = rows;
    w->cols = cols;
    w->top = top;
    w->left = left;
    w->parent = parent;
    for (int y = 0; y < rows; y++) {
        mark_clean(w, y);
        if (parent) {
            w->cell[y] = parent->cell[y + top - base_y] + (left - base_x);
        } else {
            w->cell[y] = w->owned + y * cols;
            blank(w, y, 0);
        }
    }
    w->next = windows;
    windows = w;
    return w;
}

WINDOW *newwin(int rows, int cols, int top, int left)
{
    return make_window(NULL, rows, cols, top, left);
}

WINDOW *subwin(WINDOW *parent, int rows, int cols, int top, int left)
{
    return parent ? make_window(parent, rows, cols, top, left) : NULL;
}

static bool has_children(const WINDOW *w)
{
    for (const WINDOW *child = windows; child != NULL; child = child->next) {
        if (child->parent == w) {
            return true;
        }
    }
    return false;
}

int delwin(WINDOW *w)
{
    if (w == NULL || w == stdscr || w == curscr || has_children(w)) {
        return ERR;
    }
    if (keeping) {
        return OK;
    }
    WINDOW **link = &windows;
    while (*link != NULL && *link != w) {
        link = &(*link)->next;
    }
    if (*link == NULL) {
        return ERR;
    }
    *link = w->next;
    free(w->owned);
    free(w);
    return OK;
}

typedef struct {
    WINDOW *stdscr, *curscr, *first;
    bool ended;
    int count;
} Kept; /* then `count` windows, each with the cells it owns */

static size_t owned_bytes(const WINDOW *w)
{
    return w->owned != NULL ? (size_t)w->rows * (size_t)w->cols * sizeof *w->owned : 0;
}

void *dc_term_keep(void)
{
    size_t size = sizeof(Kept);
    int count = 0;
    for (const WINDOW *w = windows; w != NULL; w = w->next, count++) {
        size += sizeof *w + owned_bytes(w);
    }
    Kept *kept = malloc(size);
    if (kept == NULL) {
        return NULL;
    }
    *kept = (Kept){ stdscr, curscr, windows, ended, count };
    char *at = (char *)(kept + 1);
    for (const WINDOW *w = windows; w != NULL; w = w->next) {
        memcpy(at, w, sizeof *w);
        if (w->owned != NULL) {
            memcpy(at + sizeof *w, w->owned, owned_bytes(w));
        }
        at += sizeof *w + owned_bytes(w);
    }
    keeping = true;
    return kept;
}

void dc_term_put_back(void *memory)
{
    Kept *kept = memory;
    keeping = false;
    while (windows != kept->first) { /* made since then; new ones go in front */
        WINDOW *w = windows;
        windows = w->next;
        free(w->owned);
        free(w);
    }
    const char *at = (const char *)(kept + 1);
    for (WINDOW *w = windows; w != NULL; w = w->next) {
        memcpy(w, at, sizeof *w);
        if (w->owned != NULL) {
            memcpy(w->owned, at + sizeof *w, owned_bytes(w));
        }
        at += sizeof *w + owned_bytes(w);
    }
    stdscr = kept->stdscr;
    curscr = kept->curscr;
    ended = kept->ended;
    free(kept);
}

void dc_term_reset(void)
{
    stdscr = curscr = NULL;
    while (windows != NULL) {
        WINDOW *w = windows;
        windows = w->next;
        free(w->owned);
        free(w);
    }
    ended = false;
}

WINDOW *initscr(void)
{
    if (stdscr == NULL) {
        WINDOW *physical = newwin(LINES, COLS, 0, 0);
        if (physical == NULL) {
            return NULL;
        }
        WINDOW *logical = newwin(LINES, COLS, 0, 0);
        if (logical == NULL) {
            delwin(physical);
            return NULL;
        }
        curscr = physical;
        stdscr = logical;
    }
    ended = false;
    return stdscr;
}

int endwin(void)
{
    ended = true;
    return OK;
}
bool isendwin(void) { return ended; }
int flushinp(void) { return OK; }
char erasechar(void) { return '\x7f'; }
char killchar(void) { return '\x15'; }

int mvwin(WINDOW *w, int top, int left)
{
    if (w == NULL || w == stdscr || w == curscr || has_children(w)) {
        return ERR;
    }
    WINDOW *parent = w->parent;
    int base_y = parent ? parent->top : 0;
    int base_x = parent ? parent->left : 0;
    int max_y = base_y + (parent ? parent->rows : LINES) - w->rows;
    int max_x = base_x + (parent ? parent->cols : COLS) - w->cols;
    if (top < base_y || top > max_y || left < base_x || left > max_x) {
        return ERR;
    }
    if (parent) {
        for (int y = 0; y < w->rows; y++) {
            w->cell[y] = parent->cell[y + top - base_y] + (left - base_x);
        }
    }
    w->top = top;
    w->left = left;
    return touchwin(w);
}

int overwrite(const WINDOW *src, WINDOW *dst)
{
    if (src == NULL || dst == NULL) {
        return ERR;
    }
    int sy0 = src->top > dst->top ? src->top : dst->top;
    int sx0 = src->left > dst->left ? src->left : dst->left;
    int sy1 = (src->top + src->rows) < (dst->top + dst->rows) ? (src->top + src->rows)
                                                              : (dst->top + dst->rows);
    int sx1 = (src->left + src->cols) < (dst->left + dst->cols) ? (src->left + src->cols)
                                                                : (dst->left + dst->cols);
    for (int y = sy0; y < sy1; y++) {
        int sr = y - src->top;
        int dr = y - dst->top;
        if (sx0 < sx1) {
            memmove(dst->cell[dr] + (sx0 - dst->left), src->cell[sr] + (sx0 - src->left),
                    (size_t)(sx1 - sx0) * sizeof(chtype));
            mark(dst, dr, sx0 - dst->left, sx1 - 1 - dst->left);
        }
    }
    return OK;
}

int touchwin(WINDOW *w)
{
    for (int y = 0; y < w->rows; y++) {
        mark(w, y, 0, w->cols - 1);
    }
    return OK;
}

int wmove(WINDOW *w, int y, int x)
{
    if (w == NULL || y < 0 || x < 0 || y >= w->rows || x >= w->cols) {
        return ERR;
    }
    w->_cury = y;
    w->_curx = x;
    w->wrapped = false;
    w->moved = true;
    return OK;
}

const char *unctrl(chtype c)
{
    static char out[5];
    unsigned ch = c & A_CHARTEXT;
    if (ch < 32 || ch == 127) {
        snprintf(out, sizeof out, "^%c", (int)(ch ^ 64));
    } else if (ch >= 128 && ch < 160) {
        snprintf(out, sizeof out, "~%c", (int)(ch - 64));
    } else {
        snprintf(out, sizeof out, "%c", (int)ch);
    }
    return out;
}

static int put_cell(WINDOW *w, chtype c)
{
    int y = w->_cury, x = w->_curx;
    w->cell[y][x] = c | w->attr;
    mark(w, y, x, x);
    if (x + 1 < w->cols) {
        w->_curx = x + 1;
        return OK;
    }
    w->wrapped = true;
    if (y + 1 >= w->rows) {
        return ERR;
    }
    w->_cury = y + 1;
    w->_curx = 0;
    return OK;
}

int dc_waddglyph(WINDOW *w, DcCell cell) { return w ? put_cell(w, cell) : ERR; }

int waddch(WINDOW *w, chtype c)
{
    if (w == NULL) {
        return ERR;
    }
    unsigned ch = c & A_CHARTEXT;
    switch (ch) {
    case '\t':
        do {
            if (put_cell(w, ' ') == ERR) {
                return ERR;
            }
        } while (w->_curx % 8 != 0);
        return OK;
    case '\n':
        wclrtoeol(w);
        if (w->_cury + 1 >= w->rows) {
            return ERR;
        }
        w->_cury++;
        w->_curx = 0;
        w->wrapped = false;
        return OK;
    case '\r':
        w->_curx = 0;
        w->wrapped = false;
        return OK;
    case '\b':
        if (w->_curx > 0) {
            w->_curx--;
        }
        w->wrapped = false;
        return OK;
    }
    if (ch < 32 || ch == 127) {
        char text[5];
        strcpy(text, unctrl(ch));
        for (const char *s = text; *s; s++) {
            if (put_cell(w, (chtype)(unsigned char)*s | (c & ~A_CHARTEXT)) == ERR) {
                return ERR;
            }
        }
        return OK;
    }
    return dc_waddglyph(w, c);
}

int waddstr(WINDOW *w, const char *s)
{
    for (; *s; s++) {
        if (waddch(w, (unsigned char)*s) == ERR) {
            return ERR;
        }
    }
    return OK;
}

static int print_args(WINDOW *w, const char *fmt, va_list args)
{
    char text[2048];
    vsnprintf(text, sizeof text, fmt, args);
    return waddstr(w, text);
}

#define PRINT_TO(w)                                                                                \
    do {                                                                                           \
        va_list args;                                                                              \
        va_start(args, fmt);                                                                       \
        int result = print_args(w, fmt, args);                                                     \
        va_end(args);                                                                              \
        return result;                                                                             \
    } while (0)

int wprintw(WINDOW *w, const char *fmt, ...) { PRINT_TO(w); }
int printw(const char *fmt, ...) { PRINT_TO(stdscr); }

int mvwprintw(WINDOW *w, int y, int x, const char *fmt, ...)
{
    if (wmove(w, y, x) == ERR) {
        return ERR;
    }
    PRINT_TO(w);
}

int mvprintw(int y, int x, const char *fmt, ...)
{
    if (wmove(stdscr, y, x) == ERR) {
        return ERR;
    }
    PRINT_TO(stdscr);
}

chtype winch(WINDOW *w) { return w->cell[w->_cury][w->_curx]; }

int werase(WINDOW *w)
{
    for (int y = 0; y < w->rows; y++) {
        blank(w, y, 0);
    }
    w->_cury = w->_curx = 0;
    w->wrapped = false;
    return OK;
}

int wclear(WINDOW *w)
{
    w->clear_next = true;
    return werase(w);
}

int wclrtoeol(WINDOW *w)
{
    if (w->wrapped && w->_cury < w->rows - 1) {
        w->wrapped = false;
    }
    if (w->wrapped) {
        return ERR;
    }
    blank(w, w->_cury, w->_curx);
    return OK;
}

int wclrtobot(WINDOW *w)
{
    int start_y = w->_cury;
    if (w->wrapped && w->_cury < w->rows - 1) {
        w->wrapped = false;
        start_y = w->_cury;
    } else if (w->wrapped) {
        return OK;
    }
    blank(w, start_y, w->_curx);
    for (int y = start_y + 1; y < w->rows; y++) {
        blank(w, y, 0);
    }
    return OK;
}

int wstandout(WINDOW *w)
{
    w->attr |= A_STANDOUT;
    return OK;
}
int wstandend(WINDOW *w)
{
    w->attr = 0;
    return OK;
}
int wclearok(WINDOW *w, bool on)
{
    w->clear_next = on;
    return OK;
}

int wrefresh(WINDOW *w)
{
    if (w == NULL || curscr == NULL) {
        return ERR;
    }
    ended = false;
    if (w != curscr) {
        if (w->clear_next) {
            touchwin(w);
            w->clear_next = false;
        }
        for (int y = 0; y < w->rows; y++) {
            int first = w->dirty_from[y];
            if (first < 0) {
                continue;
            }
            int count = w->dirty_to[y] - first + 1;
            memmove(curscr->cell[y + w->top] + w->left + first, w->cell[y] + first,
                    (size_t)count * sizeof(chtype));
            mark_clean(w, y);
        }
        curscr->_cury = w->_cury + w->top;
        curscr->_curx = w->_curx + w->left;
        w->moved = false;
    }
    dc_term_on_refresh();
    return OK;
}

int wgetnstr(WINDOW *w, char *out, int max)
{
    if (out == NULL || max < 0 || wrefresh(w) == ERR) {
        return ERR;
    }
    return dc_term_read_line(out, max);
}

int dc_getch(void)
{
    dc_term_before_key();
    return dc_term_read_key();
}

void dc_term_before_key(void)
{
    if (stdscr == NULL) {
        return;
    }
    bool changed = stdscr->moved || stdscr->clear_next;
    for (int y = 0; y < stdscr->rows; y++) {
        changed |= stdscr->dirty_from[y] >= 0;
    }
    if (changed) {
        wrefresh(stdscr);
    }
}
