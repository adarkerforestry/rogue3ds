/* The game on both screens: what it says, its questions and the player's answers. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "dc_app.h"
#include "dc_grid.h"
#include "dc_later.h"
#include "dc_plan.h"
#include "dc_vault.h"

#define SAVE_EVERY_MS 60000 /* a dead battery loses this much at most */
#define KEEP_PAGE_MS                                                                               \
    150 /* a page that was answered stays this long at most while the game works                   \
         */

static PadState pad;
MessageLog journal;
static char message[sizeof app.game.message];
static bool message_held; /* it is the app's own, and stays until the next key */
static bool leaving;      /* Save and quit was chosen */
static uint32_t early;    /* START or Y, pressed while the game was still busy */
static unsigned seen_version, keys_sent, logged_at, saved_at;
static uint64_t save_due, asked_at;
static int saved_level;
static bool whole_map;
static bool answered;          /* the newest view had its key: wait for another */
static unsigned drawn_version; /* the newest question that was on the screen */

/* A direction that goes on from a message is also the next move. What the game said in between is
 * shown with what it says about that move. */
static char carried[sizeof app.game.message];
static bool carrying; /* the question that came with it is still open */

static const char *page_name; /* what the player chose, for a page that has no title of its own */

/* ---- the game's view ---- */

void look_again(void)
{
    const unsigned version = run_state().version;
    if (version == seen_version) {
        return;
    }
    seen_version = version;
    answered = false;
    run_look(&app.game);
    View *v = &app.game;
    /* After the end the map would only be there for a moment, before the scores. */
    if (v->shows != SHOWS_MAP || app.top == TOP_MAP || (v->asking && v->ask == ASK_COMMAND)) {
        app.top = v->shows == SHOWS_GRAVE ? TOP_GRAVE
                  : v->shows == SHOWS_WIN ? TOP_PICTURE
                                          : TOP_MAP;
    }
    if (plan_is_unseen() || v->shows == SHOWS_PAGE) {
        return;
    }
    if (v->shows == SHOWS_MAP) {
        const int far_x = abs(v->map.hero_x - app.shown.map.hero_x),
                  far_y = abs(v->map.hero_y - app.shown.map.hero_y);
        /* A run whose steps aren't shown ends at once: the camera mustn't glide there as if they
         * were. */
        app.jump |= v->map.level != app.shown.map.level || v->map.width != app.shown.map.width
                    || far_x > 2 || far_y > 2;
        view_copy(&app.shown, v);
        return;
    }
    memcpy(app.shown.bar, v->bar, sizeof v->bar);
    if (v->shows == SHOWS_WIN && dc_game.win_art != NULL) {
        Picture art;
        dc_game.win_art(&art);
        show_picture(&art);
    }
}

static void send(int key)
{
    plan_sent(&app.game, key);
    message_held = false;
    if (drawn_version == seen_version) { /* what was carried has been seen */
        carried[0] = '\0';
    }
    carrying = false;
    answered = true;
    keys_sent++;
    run_send(key);
}

void say(const char *what)
{
    snprintf(message, sizeof message, "%s", what);
    message_held = true;
}

/* The game waits for a command that nobody saw it ask for. */
static bool is_unseen_command(void)
{
    const View *v = &app.game;
    return v->asking && v->ask == ASK_COMMAND && drawn_version != seen_version && !answered;
}

static void carry(const char *heard)
{
    snprintf(carried, sizeof carried, "%s", heard);
    carrying = true;
}

/* What was carried and what came after it, if each has a line of its own. */
static void show_message(const char *heard)
{
    if (carried[0] == '\0' || carrying) {
        carried[0] = '\0';
        carrying = false;
        snprintf(message, sizeof message, "%s", heard);
    } else if (heard[0] == '\0') {
        snprintf(message, sizeof message, "%s", carried);
    } else if (strlen(carried) < GRID_COLS && strlen(heard) <= GRID_COLS) {
        snprintf(message, sizeof message, "%-*s%s", GRID_COLS, carried, heard);
    } else {
        snprintf(message, sizeof message, "%s", heard);
    }
}

/* What the game says, for the screen and for the journal. */
static void hear(bool move_is_due)
{
    const View *v = &app.game;
    if (message_held || answered || v->shows != SHOWS_MAP || plan_is_unseen()) {
        return;
    }
    if (!v->asking
        && v->message[0]
               == '\0') { /* it is still at work: what it said last stays until there is more */
        return;
    }
    char heard[sizeof message];
    snprintf(heard, sizeof heard, "%s", v->message);
    text_symbols(settings.view.symbols, heard);
    if (!v->asking) {
        show_message(heard);
        return;
    }
    if (heard[0] != '\0') {
        if (!v->is_question && logged_at != keys_sent) {
            log_add(&journal, heard);
        }
    } else if (v->ask == ASK_COMMAND) { /* or you couldn't tell if a button did anything */
        plan_remark(v, heard, sizeof heard);
    }
    logged_at = keys_sent;
    if (move_is_due) {
        carry(heard);
    } else {
        show_message(heard);
    }
}

/* ---- starting and ending ---- */

static void step_play(const Input *in);
static void draw_play(void);
static const Page page_play = { step_play, draw_play };

void back_to_game(void) { app.page = &page_play; }

/* The game often asks again at once. Until it does, the page that was answered stays on the screen,
 * or what is behind it would show for a moment. */
static const Page *answered_page;
static uint64_t answered_at;
static void draw_answered(void) { answered_page->draw(); }
static const Page page_answered = { step_play, draw_answered };

static void leave_page(void)
{
    if (app.page == &page_play || app.page == &page_answered) {
        return;
    }
    answered_page = app.page;
    answered_at = plat_ms();
    app.page = &page_answered;
}

void clear_view(void)
{
    app.shown = (View){ .ask = ASK_KEY };
    map_clear(&app.shown.map, 1, 1);
    app.jump = true;
    app.top = TOP_MAP;
    seen_version = run_state().version - 1;
    look_again();
}

/* The seed is the moment the game began. */
static int32_t new_seed(void)
{
    return (int32_t)plat_date();
}

void begin_play(DcStart start)
{
    NewGame g = { .seed = new_seed(),
                  .fixes = start == START_RESTORE              ? vault_fixes()
                           : !VERSION_CHOICE || settings.fixed ? dc_game.fixes
                                                               : 0 };
    snprintf(g.name, sizeof g.name, "%s", option_text(OPTION_NAME));
    if (dc_game.start_line != NULL) {
        dc_game.start_line(g.options, sizeof g.options);
    }
    note("start %d seed %ld fixes %d", (int)start, (long)g.seed, g.fixes);
    run_start(start, &g);
    plan_reset();
    memset(&pad, 0, sizeof pad);
    memset(&journal, 0, sizeof journal);
    forget_tabs();
    message[0] = carried[0] = '\0';
    carrying = false;
    page_name = NULL;
    early = 0;
    leaving = message_held = false;
    app.in_game = true;
    asked_at = plat_ms();
    clear_view();
    saved_level = app.game.map.level;
    saved_at = keys_sent;
    save_due = plat_ms() + SAVE_EVERY_MS;
    back_to_game();
}

static void game_over(void)
{
    static char body[LOG_TEXT_MAX];
    if (!run_wait_end(0)) {
        return;
    }
    app.in_game = false;
    note("game ended, saved %d, save took %.2f ms", leaving, (double)run_save_ms());
    if (leaving) {
        open_title();
        return;
    }
    if (dc_game.scores != NULL) {
        dc_game.scores(run_text(), body, sizeof body);
    } else {
        snprintf(body, sizeof body, "%s", run_text());
    }
    if (app.top == TOP_MAP) {
        show_picture(&dc_game.title_art);
    }
    show_text("The end", body[0] ? body : "The game is over.", "A Back to the title", open_title);
    text_hold(1000);
}

void save_and_quit(void)
{
    leaving = true;
    leave_page();
    run_send(KEY_SAVE);
}

/* While the player keeps playing: into memory (a few milliseconds), then to the card. */
static void save_sometimes(void)
{
    const int level = app.game.map.level;
    if (dc_game.save == NULL || keys_sent == saved_at
        || (level == saved_level && plat_ms() < save_due)) {
        return;
    }
    saved_level = level;
    saved_at = keys_sent;
    save_due = plat_ms() + SAVE_EVERY_MS;
    run_snapshot();
}

/* ---- the game's questions ---- */

void act(const Action *a, int item_key)
{
    leave_page();
    page_name = a->label;
    if (!travel_begin(&app.game, a->keys)) {
        plan_action(a, -1, item_key);
    } else if (monster_shown(&app.game.map)) {
        travel_stop();
        say("Not with a monster in sight.");
    }
}

static void reply(int key)
{
    leave_page();
    send(key);
}

static void reply_cancel(void) { reply(KEY_ESCAPE); }
static int go_on_key(void) { return app.game.answer ? app.game.answer : ' '; }
static void reply_go_on(void) { reply(go_on_key()); }
static void reply_item(int i) { reply(app.game.list.item[i].key); }
static void reply_symbol(int i) { reply('!' + i); }

/* A line: what the game has put there comes off first. */
static void type_line(const char *text)
{
    char line[OPTION_TEXT_MAX + 64];
    int n = app.game.typed < 60 ? app.game.typed : 60;
    memset(line, '\b', (size_t)n);
    snprintf(line + n, sizeof line - (size_t)n, "%s", text);
    leave_page();
    plan_text(line);
}

static void reply_number(int value)
{
    char text[16];
    snprintf(text, sizeof text, "%d", value);
    type_line(text);
}

static void open_choice(void)
{
    menu_page(app.game.question, 1, reply_item, reply_cancel);
    menu_is_question();
    menu.empty = "There is nothing to choose from.";
    for (int i = 0; i < app.game.list.count; i++) {
        menu_add(&menu, app.game.list.item[i].text);
    }
    menu_place(&menu, app.game.list_at, 0);
}

static void open_any_symbol(void)
{
    char all['~' - '!' + 2] = "";
    for (int i = 0; i <= '~' - '!'; i++) {
        all[i] = (char)('!' + i);
    }
    symbol_page(app.game.question, all, reply_symbol, reply_cancel);
    menu_is_question();
}

static void ask_line(void)
{
    char text[OPTION_TEXT_MAX];
    if (plat_ask_text(app.game.question, "", false, text, sizeof text)) {
        type_line(text);
    } else {
        send(KEY_ESCAPE);
    }
}

/* Questions that get a page of their own. */
static bool open_question(void)
{
    const View *v = &app.game;
    switch (v->ask) {
    case ASK_PAGE:
        if (v->shows == SHOWS_GRAVE) {
            return false;
        }
        show_text(v->page_title[0]    ? v->page_title
                  : page_name != NULL ? page_name
                                      : dc_game.title,
                  v->page, "A Go on", reply_go_on);
        return true;
    case ASK_KEY:
        if (v->list.count <= 2) {
            return false;
        }
        open_choice();
        return true;
    case ASK_CHOICE: open_choice(); return true;
    case ASK_SYMBOL: open_any_symbol(); return true;
    case ASK_TEXT: ask_line(); return true;
    case ASK_NUMBER:
        ask_number(&(NumberQuestion){ v->question, v->detail, v->low, v->high, v->start,
                                      reply_number, reply_cancel });
        return true;
    default: return false;
    }
}

/* The answers in boxes along the bottom. Touching one does what it says. */
static const char *hint_for(const View *v)
{
    static char keys[48];
    switch (v->ask) {
    case ASK_MORE: return "Any button Go on";
    case ASK_PAGE: return "A Go on";
    case ASK_DIRECTION: return "Any direction|B Cancel";
    case ASK_YES_NO: return "A Yes|B No";
    case ASK_KEY:
        snprintf(keys, sizeof keys, "%.16s|%.16s|B Cancel", v->list.item[0].text,
                 v->list.count > 1 ? v->list.item[1].text : "");
        return keys;
    default: return "";
    }
}

static Do touched(const View *v, const PlatInput *in)
{
    if (!in->touch) {
        return DO_NOTHING;
    }
    if (v->ask == ASK_MORE || v->ask == ASK_PAGE) {
        return DO_GO_ON;
    }
    if (in->touch_y < TABS_Y) {
        return DO_NOTHING;
    }
    const int half = in->touch_x < 160, third = in->touch_x * 3 / 320;
    switch (v->ask) {
    case ASK_YES_NO: return half ? DO_YES : DO_NO;
    case ASK_KEY: return third == 0 ? DO_LEFT : third == 1 ? DO_RIGHT : DO_CANCEL;
    case ASK_DIRECTION: return half ? DO_NOTHING : DO_CANCEL;
    default: return DO_NOTHING;
    }
}

/* What a button means is a key, or -1 when it takes a plan for several. */
static int key_for(PadAct a, const View *v)
{
    const Controls *c = dc_game.controls;
    switch (a.what) {
    case DO_GO_ON: return go_on_key();
    case DO_YES: return c->yes ? c->yes : 'y';
    case DO_NO: return c->no ? c->no : 'n';
    case DO_LEFT: return v->list.item[0].key;
    case DO_RIGHT: return v->list.count > 1 ? v->list.item[1].key : -1;
    case DO_CANCEL: return KEY_ESCAPE;
    case DO_WAY:
    case DO_MOVE: return c->way[a.way];
    case DO_HERE: return v->here ? v->here : -1;
    default: return -1;
    }
}

static void plan_run(int way)
{
    const Controls *c = dc_game.controls;
    const char *run = c->run != NULL ? c->run : "%d";
    plan_action(&(Action){ .keys = settings.careful_run && c->careful != NULL ? c->careful : run },
                way, 0);
}

static void carry_out(PadAct a, const View *v)
{
    int key = key_for(a, v);
    if (key < 0) {
        switch (a.what) {
        case DO_RUN: plan_run(a.way); break;
        case DO_FIGHT: plan_fight(a.way, v); break;
        case DO_HERE:
        case DO_REST: plan_action(&dc_game.controls->rest, -1, 0); break;
        case DO_SEARCH: plan_action(&dc_game.controls->search, -1, 0); break;
        default: return;
        }
        key = plan_next(v);
    }
    if (v->ask == ASK_COMMAND) {
        page_name = NULL;
    }
    if (key >= 0) {
        if (is_unseen_command()) {
            hear(true);
        }
        send(key);
    }
}

/* Keys that nobody presses: the plan's, and the app's own business. */
static bool send_planned(const View *v)
{
    char keys[64];
    int key = plan_next(v);
    if (key < 0 && v->ask == ASK_COMMAND && dc_game.catch_up != NULL
        && dc_game.catch_up(keys, sizeof keys)) {
        plan_unseen(keys);
        key = plan_next(v);
    }
    if (key < 0 && v->ask == ASK_COMMAND && traveling()) {
        const int way = travel_way(v);
        key = way >= 0 ? dc_game.controls->way[way] : -1;
    }
    if (key >= 0) {
        send(key);
    }
    return key >= 0;
}

/* Which tab the player wants, if any. */
static Tab tab_wanted(const Input *in)
{
    const uint32_t wanted = in->pad.pressed | early;
    early = 0;
    if (wanted & PAD_START) {
        return TAB_MENU;
    }
    if (wanted & PAD_Y) {
        return TAB_ITEMS;
    }
    return in->pad.touch && in->pad.touch_y >= TABS_Y ? tab_at(in->pad.touch_x) : TAB_NONE;
}

static void take_buttons(const Input *in, const View *v)
{
    const bool four_ways = dc_game.controls->four_ways;
    const PadInput buttons = { in->pad.pressed,
                               four_ways ? in->held : in->pad.held,
                               v->ask,
                               v->hp,
                               v->here != 0,
                               v->calm,
                               v->hp < v->hp_most,
                               four_ways };
    const PadAct act = pad_step(&pad, &buttons, true, in->ms);
    const Do touch = touched(v, &in->pad);
    carry_out(touch != DO_NOTHING ? (PadAct){ touch, 0 } : act, v);
}

/* The game is waiting with no key chosen: send one, or open the page that will. */
static void answer(const Input *in)
{
    const View *v = &app.game;
    if (send_planned(v) || open_question()) {
        return;
    }
    back_to_game();
    if (v->ask == ASK_COMMAND) {
        save_sometimes();
        const Tab tab = tab_wanted(in);
        if (tab != TAB_NONE) {
            open_tab(tab);
            return;
        }
    } else if (drawn_version
               != seen_version) { /* nobody can have answered what wasn't there to see */
        pad_step(&pad, &(PadInput){ .pressed = in->pad.pressed, .held = in->pad.held }, false,
                 in->ms);
        return;
    }
    take_buttons(in, v);
}

static void go_on(const RunState *state, const Input *in)
{
    if (!state->running) {
        game_over();
    } else if (leaving && state->waiting && state->save_failed) {
        leaving = false;
        note("the game could not be saved");
        show_text("Can't save",
                  "There was not enough memory to save.\n\nYour game is still running.",
                  "A Back to the game", back_to_game);
    } else if (state->waiting && !leaving && !answered && state->version == seen_version) {
        answer(in);
    } else {
        pad_step(&pad, &(PadInput){ .pressed = in->pad.pressed, .held = in->pad.held }, false,
                 in->ms);
        early |= in->pad.pressed & (PAD_START | PAD_Y);
    }
}

static void step_play(const Input *in)
{
    const RunState state = run_state();
    if (in->pad.pressed != 0 || in->pad.touch) { /* also between two of the game's questions */
        travel_stop();
    }
    if (in->pad.touch && in->pad.touch_y / GRID_H == MAP_TOGGLE_ROW
        && in->pad.touch_x >= MAP_TOGGLE_COL * GRID_W) {
        whole_map = !whole_map;
    }
    if (state.waiting || !state.running) {
        asked_at = plat_ms();
    }
    if (app.page == &page_answered && !leaving && plat_ms() - answered_at > KEEP_PAGE_MS) {
        back_to_game();
    }
    go_on(&state, in);
    if (vault_take_failure()) {
        note("the card refused a save");
        say("Couldn't save to the SD card. Trying again later.");
    }
}

/* ---- drawing ---- */

void draw_game(const char *said, const char *hint, bool tabs)
{
    PlayLook look = look_now();
    look.whole = whole_map;
    draw_top();
    bottom_play(&app.shown, said, hint, tabs, &look);
}

static void draw_play(void)
{
    const bool move_is_due = is_unseen_command() && pad_move_is_due(&pad);
    hear(move_is_due);
    static const char *hint = "";
    static bool tabs = true;
    const View *v = &app.game;
    const RunState state = run_state();
    /* A game's own moves take milliseconds. Two seconds with no question isn't one. */
    const bool slow = plat_ms() - asked_at > 2000;
    /* Between two questions the last one's buttons stay, or others would show for a moment. */
    if (slow) {
        hint = "One moment";
        tabs = false;
    } else if (state.waiting && state.version == seen_version && v->asking && !answered
               && !move_is_due) {
        hint = hint_for(v);
        tabs = v->ask == ASK_COMMAND;
        drawn_version = seen_version;
    }
    draw_game(app.top == TOP_GRAVE ? "" : message, hint, tabs);
}
