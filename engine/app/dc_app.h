/* What the app's own files share. Everything here belongs to the thread that draws. */
#ifndef DC_APP_H
#define DC_APP_H

#include "dc_bottom.h"
#include "dc_log.h"
#include "dc_pad.h"
#include "dc_plat.h"
#include "dc_run.h"
#include "dc_settings.h"

typedef struct {
    PlatInput pad;
    uint32_t pressed, held; /* the same buttons, with one axis at a time and repeating: for lists */
    int ms;                 /* since the frame before */
} Input;

/* What the bottom screen is, and who gets the buttons. */
typedef struct {
    void (*step)(const Input *in);
    void (*draw)(void);
} Page;

typedef enum { TOP_MAP, TOP_PICTURE, TOP_GRAVE } Top;
extern struct App {
    const Page *page;
    View game;  /* the newest */
    View shown; /* the newest that showed the dungeon, or a picture made of map symbols */
    Top top;
    bool in_game; /* settings and manual go back to the game, not the title */
    bool jump;    /* the camera goes straight there */
    unsigned frame;
} app;

/* ---- dc_main.c ---- */
void note(const char *format, ...) __attribute__((format(printf, 1, 2)));
void draw_top(void);
void show_picture(const Picture *p);
float slider(void);
PlayLook look_now(void); /* of the bottom screen, as the settings have it */

/* ---- dc_pages.c ---- */

void draw_text_page(const TextPage *t); /* with the top screen */

/* A text to read. `done` is where leaving it leads. */
void show_text(const char *title, const char *body, const char *leave, void (*done)(void));
void text_at_end(void);
void text_hold(int ms); /* can't close sooner: A is still mashed when the last blow lands */
void text_turns(const char *where, void (*turn)(int by)); /* it is one page of several */

/* A list to choose from: menu_page, then menu_add for each, then menu_place. The labels have to
 * stay. */
extern Menu menu;
void menu_page(const char *title, int columns, void (*choose)(int item), void (*back)(void));
void menu_turns(void (*turn)(int item, int by)); /* left and right change what the cursor is on */
void menu_is_question(void); /* START doesn't leave it: the game waits for the answer */
void menu_first(bool (*step)(const Input *in)); /* sees the buttons before the menu does */

/* A number with the D-pad. */
typedef struct {
    const char *question, *detail;
    int low, high, start;
    void (*done)(int value);
    void (*back)(void);
} NumberQuestion;
void ask_number(const NumberQuestion *q);

/* Runs `work` after everything that is being written, while drawing goes on. */
void on_card(void (*work)(void));

/* ---- dc_title.c ---- */
void open_title(void);
void open_manual(void);
void go_up(void); /* out of a page that the game's menus and the title share */

/* ---- dc_setup.c ---- */
void open_settings(void);
void open_game_options(void);
bool has_game_options(void);

/* ---- dc_play.c ---- */
extern MessageLog journal;
void begin_play(DcStart start);
void back_to_game(void);
void act(const Action *a, int item_key); /* what a menu chose; 0 without an item */
void say(const char *what);              /* the app's own words, in the message's place */
void save_and_quit(void);
void clear_view(void); /* another game: clear out the last one */
void look_again(void); /* fetches the game's newest view */
void draw_game(const char *said, const char *hint, bool tabs);

/* ---- dc_tabs.c ---- */
void forget_tabs(void);
void open_tab(Tab wanted); /* only while the game waits for a command */
void open_game_tab(void);  /* the one that was open last */
void symbol_page(const char *title, const char *symbols, void (*choose)(int), void (*back)(void));

#endif
