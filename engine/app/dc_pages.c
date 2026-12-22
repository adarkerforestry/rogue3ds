/* The pages every game shares: a text, a list to choose from, a number, and waiting for the card.
 */
#include <limits.h>
#include <stdio.h>
#include <string.h>

#include "dc_app.h"
#include "dc_gfx.h"
#include "dc_grid.h"
#include "dc_later.h"
#include "dc_limit.h"
#include "dc_vault.h"

void draw_text_page(const TextPage *t)
{
    draw_top();
    const PlayLook look = look_now();
    bottom_text(t, &look);
}

/* ---- text ---- */

static struct {
    char title[64], leave[24], where[12];
    char body[LOG_TEXT_MAX + 1];
    int top, last; /* the first line shown, and the furthest one that can be */
    uint64_t ready;
    void (*done)(void);
    void (*turn)(int by);
} text;

/* Touching the arrows in the corner turns a whole page. */
static bool touched_arrows(const PlatInput *in)
{
    return in->touch && text.last > 0 && in->touch_x >= MENU_UP_X;
}

static int lines_to_scroll(const Input *in)
{
    if (touched_arrows(&in->pad)) {
        return in->pad.touch_x < MENU_DOWN_X ? 1 - TEXT_ROWS : TEXT_ROWS - 1;
    }
    if ((in->pressed & (PAD_UP | PAD_DOWN)) == 0
        && app.frame % 5 != 0) { /* held: 12 lines a second */
        return 0;
    }
    return in->held & PAD_DOWN ? 1 : in->held & PAD_UP ? -1 : 0;
}

/* One page of several: "B Back" and "< 2/6 >" are at the bottom. */
static void step_turns(const Input *in, bool touch)
{
    enum { WHERE_X = 88, WHERE_MIDDLE = 132, WHERE_END = 176 };
    const int x = touch && in->pad.touch_y >= MENU_FOOTER_Y ? in->pad.touch_x : WHERE_END;
    if ((in->pressed & PAD_B) || x < WHERE_X) {
        text.done();
    } else if ((in->pressed & (PAD_RIGHT | PAD_A)) || (x >= WHERE_MIDDLE && x < WHERE_END)) {
        text.turn(1);
    } else if ((in->pressed & PAD_LEFT) || x < WHERE_MIDDLE) {
        text.turn(-1);
    }
}

static void step_text(const Input *in)
{
    if (plat_ms() < text.ready) {
        return;
    }
    const bool touch = in->pad.touch && !touched_arrows(&in->pad);
    text.top = limit(text.top + lines_to_scroll(in), 0, text.last);
    if (text.turn != NULL) {
        step_turns(in, touch);
    } else if (touch || (in->pressed & ~(uint32_t)PAD_DIRECTIONS)) {
        text.done();
    }
}

static void draw_text(void)
{
    draw_text_page(&(TextPage){ text.title, text.body, text.top, text.leave, text.where });
}

static const Page page_text = { step_text, draw_text };

void show_text(const char *title, const char *body, const char *leave, void (*done)(void))
{
    snprintf(text.title, sizeof text.title, "%s", title);
    snprintf(text.body, sizeof text.body, "%s", body);
    snprintf(text.leave, sizeof text.leave, "%s", leave);
    text.where[0] = '\0';
    text.top = 0;
    text.last = limit(grid_lines(text.body, TEXT_COLS) - TEXT_ROWS, 0, INT_MAX);
    text.ready = 0;
    text.done = done;
    text.turn = NULL;
    app.page = &page_text;
}

void text_at_end(void) { text.top = text.last; }
void text_hold(int ms) { text.ready = plat_ms() + (uint64_t)ms; }

void text_turns(const char *where, void (*turn)(int by))
{
    snprintf(text.where, sizeof text.where, "%s", where);
    text.turn = turn;
}

/* ---- menus ---- */

Menu menu;
static struct {
    void (*choose)(int item);
    void (*back)(void);
    void (*turn)(int item, int by);
    bool (*first)(const Input *in);
    bool question;
} on;

static void step_menu(const Input *in)
{
    if (on.first != NULL && on.first(in)) {
        return;
    }
    if (app.in_game && !on.question && (in->pressed & PAD_START)) {
        back_to_game();
        return;
    }
    if (on.turn != NULL && (in->pressed & (PAD_LEFT | PAD_RIGHT))) {
        on.turn(menu.cursor, in->pressed & PAD_LEFT ? -1 : 1);
        return;
    }
    const int item = menu_step(&menu, in->pressed, in->pad.touch, in->pad.touch_x, in->pad.touch_y);
    if (item >= 0) {
        on.choose(item);
    } else if (item == MENU_BACK && on.back != NULL) {
        on.back();
    }
}

static void draw_menu(void)
{
    draw_top();
    const PlayLook look = look_now();
    bottom_menu(&menu, on.back != NULL, vault_writing() ? "Saving" : "", &look);
}

static const Page page_menu = { step_menu, draw_menu };

void menu_page(const char *title, int columns, void (*choose)(int item), void (*back)(void))
{
    menu_open(&menu, title, columns);
    memset(&on, 0, sizeof on);
    on.choose = choose;
    on.back = back;
    app.page = &page_menu;
}

void menu_turns(void (*turn)(int item, int by)) { on.turn = turn; }
void menu_is_question(void) { on.question = true; }
void menu_first(bool (*step)(const Input *in)) { on.first = step; }

/* ---- a number ---- */

static struct {
    char question[64], detail[80];
    NumberQuestion asked;
    int value, held_ms;
} number;

static int step_of(uint32_t ways)
{
    return ways & PAD_UP      ? 1
           : ways & PAD_DOWN  ? -1
           : ways & PAD_RIGHT ? 10
           : ways & PAD_LEFT  ? -10
                              : 0;
}

/* The D-pad, again and again while it is held, and the arrows for a finger. */
static int number_change(const Input *in)
{
    enum { WAIT = 350, REPEAT = 60 };
    if (in->pad.touch && in->pad.touch_x >= MENU_UP_X) {
        return in->pad.touch_x < MENU_DOWN_X ? 1 : -1;
    }
    const uint32_t ways = in->pad.held & PAD_DIRECTIONS;
    if (ways == 0 || (in->pad.pressed & PAD_DIRECTIONS)) {
        number.held_ms = WAIT;
        return step_of(ways);
    }
    number.held_ms -= in->ms;
    if (number.held_ms > 0) {
        return 0;
    }
    number.held_ms = REPEAT;
    return step_of(ways);
}

static void step_number(const Input *in)
{
    number.value = limit(number.value + number_change(in), number.asked.low, number.asked.high);
    if (in->pad.pressed & PAD_A) {
        number.asked.done(number.value);
    } else if (in->pad.pressed & PAD_B) {
        number.asked.back();
    }
}

static void draw_number(void)
{
    char body[160];
    snprintf(body, sizeof body, "%s%s     %d\n\n%d to %d\n\nUp and down: 1\nLeft and right: 10",
             number.detail, number.detail[0] ? "\n\n" : "", number.value, number.asked.low,
             number.asked.high);
    draw_text_page(&(TextPage){ number.question, body, 0, "A Take it", "B Cancel" });
}

static const Page page_number = { step_number, draw_number };

void ask_number(const NumberQuestion *q)
{
    snprintf(number.question, sizeof number.question, "%s", q->question);
    snprintf(number.detail, sizeof number.detail, "%s", q->detail);
    number.asked = *q;
    number.value = limit(q->start, q->low, q->high);
    app.page = &page_number;
}

/* ---- waiting for the card ---- */

/*
 * A large or nearly full card can take 12 seconds over a single new folder or file. The thread that
 * draws must not wait for that, or the console looks frozen.
 */
void on_card(void (*work)(void))
{
    enum { PATIENCE_MS = 400 };
    static const char busy[] =
        "Waiting for the SD card.\n\n"
        "A large or nearly full card can take a while. The game isn't frozen.";
    const uint64_t began = plat_ms();
    PlatInput unused;
    if (!later_run(work)) {
        work();
    }
    while (!later_idle() && plat_running()) {
        plat_input(&unused); /* what is pressed meanwhile was meant for something else */
        gfx_frame_begin();
        if (plat_ms() - began > PATIENCE_MS) {
            draw_text_page(&(TextPage){ "One moment", busy, 0, "", "" });
        } else if (app.page == NULL) {
            draw_text_page(&(TextPage){ dc_game.title, "", 0, "", "" });
        } else {
            app.page->draw();
        }
        gfx_frame_end();
    }
    later_wait(); /* the program is being closed: finish what was begun */
    if (plat_ms() - began > 1000) {
        note("the card took %llu ms", (unsigned long long)(plat_ms() - began));
    }
}
