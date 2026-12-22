/*
 * A stand-in for the curses terminal library, based on the subset used by UMoria 5.6.
 *
 * Follows ncurses behavior closely so the 3DS screen matches the Linux ncurses reference
 * byte-for-byte.
 */
#ifndef DC_CURSES_H
#define DC_CURSES_H

#include "dc_terminal.h"

#include <stdarg.h>
#include <stdbool.h>
#include <stdio.h>

#ifndef TRUE
#define TRUE 1
#define FALSE 0
#endif
#define OK 0
#define ERR (-1)

#define LINES (dc_term_rows())
#define COLS (dc_term_cols())

typedef DcCell chtype;
#define A_CHARTEXT DC_GLYPH_MASK
#define A_STANDOUT DC_STANDOUT

typedef struct TermWindow {
    int _cury, _curx;
    int rows, cols;
    int top, left;
    bool wrapped; /* the last character filled the last column */
    bool moved;
    bool clear_next; /* clearok() flag */
    chtype attr;
    chtype *cell[DC_TERMINAL_LIMIT];     /* rows; a subwindow points into its parent's */
    short dirty_from[DC_TERMINAL_LIMIT]; /* -1 when row is unchanged since last refresh */
    short dirty_to[DC_TERMINAL_LIMIT];
    struct TermWindow *parent, *next;
    chtype *owned; /* NULL for a subwindow */
} WINDOW;

extern WINDOW *stdscr, *curscr;

WINDOW *initscr(void);
int endwin(void);
bool isendwin(void);
WINDOW *newwin(int rows, int cols, int top, int left);
WINDOW *subwin(WINDOW *parent, int rows, int cols, int top, int left);
int delwin(WINDOW *w);
int mvwin(WINDOW *w, int top, int left);
int overwrite(const WINDOW *src, WINDOW *dst);
int touchwin(WINDOW *w);

int wmove(WINDOW *w, int y, int x);
int waddch(WINDOW *w, chtype c);
int waddstr(WINDOW *w, const char *s);
int wprintw(WINDOW *w, const char *fmt, ...);
int mvwprintw(WINDOW *w, int y, int x, const char *fmt, ...);
int printw(const char *fmt, ...);
int mvprintw(int y, int x, const char *fmt, ...);
chtype winch(WINDOW *w);
int werase(WINDOW *w);
int wclear(WINDOW *w);
int wclrtoeol(WINDOW *w);
int wclrtobot(WINDOW *w);
int wstandout(WINDOW *w);
int wstandend(WINDOW *w);
int wclearok(WINDOW *w, bool on);
int wrefresh(WINDOW *w);
int wgetnstr(WINDOW *w, char *out, int max);
int dc_getch(void);
/* Write a glyph byte literally, including the CP437 graphics in the control range. */
int dc_waddglyph(WINDOW *w, DcCell cell);
const char *unctrl(chtype c);

#define getyx(w, y, x) ((y) = (w)->_cury, (x) = (w)->_curx)
#define getmaxy(w) ((w)->rows)
#define getmaxx(w) ((w)->cols)
#define move(y, x) wmove(stdscr, y, x)
#define addch(c) waddch(stdscr, c)
#define addstr(s) waddstr(stdscr, s)
#define inch() winch(stdscr)
#define clear() wclear(stdscr)
#define erase() werase(stdscr)
#define clrtoeol() wclrtoeol(stdscr)
#define clrtobot() wclrtobot(stdscr)
#define refresh() wrefresh(stdscr)
#define standout() wstandout(stdscr)
#define standend() wstandend(stdscr)
#define clearok(w, on) wclearok(w, (on) != 0)
#define getch() dc_getch()
#define mvwaddch(w, y, x, c) (wmove(w, y, x) == ERR ? ERR : waddch(w, c))
#define mvwaddstr(w, y, x, s) (wmove(w, y, x) == ERR ? ERR : waddstr(w, s))
#define mvwinch(w, y, x) (wmove(w, y, x) == ERR ? (chtype)ERR : winch(w))
#define mvaddch(y, x, c) mvwaddch(stdscr, y, x, c)
#define mvaddstr(y, x, s) mvwaddstr(stdscr, y, x, s)
#define mvinch(y, x) mvwinch(stdscr, y, x)

/* Settings of a physical terminal: accepted as no-ops. */
#define leaveok(w, on) (OK)
#define idlok(w, on) (OK)
#define keypad(w, on) (OK)
#define scrollok(w, on) (OK)
#define nodelay(w, on) (OK)
#define raw() (OK)
#define cbreak() (OK)
#define nocbreak() (OK)
#define crmode() (OK)
#define nocrmode() (OK)
#define noecho() (OK)
#define echo() (OK)
#define nl() (OK)
#define nonl() (OK)
#define mvcur(a, b, c, d) (OK)
#define baudrate() (38400)

int flushinp(void);
char erasechar(void);
char killchar(void);

#endif
