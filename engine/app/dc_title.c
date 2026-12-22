/* Everything outside a game: the title, a new or saved game, the manual and scores. */
#include <stdio.h>
#include <string.h>

#include "dc_app.h"
#include "dc_later.h"
#include "dc_vault.h"

void go_up(void) { app.in_game ? open_game_tab() : open_title(); }

static int entry_at; /* the title's line that was chosen last; after a game, the first */

/* ---- a new game ---- */

static void start_new(void)
{
    entry_at = 0;
    begin_play(START_NEW);
}

static void choose_lose_save(int i) { i == 0 ? open_title() : start_new(); }

static void ask_lose_save(void)
{
    if (vault_state() == VAULT_EMPTY) {
        start_new();
        return;
    }
    menu_page("Lose your saved game?", 1, choose_lose_save, open_title);
    menu_add(&menu, "Keep the saved game");
    menu_add(&menu, "Start a new game");
}

/* First of all, who goes down there. The last one's name is already typed in. */
static bool ask_name(void)
{
    char *name = settings_name();
    if (name == NULL) {
        return true;
    }
    if (!plat_ask_text("Name", name, false, name, OPTION_TEXT_MAX)) {
        return false;
    }
    settings_save();
    return true;
}

static void open_new_game(void)
{
    if (ask_name()) {
        ask_lose_save();
    }
}

static const char *damaged_copy;
static void set_aside(void) { damaged_copy = vault_set_aside(); }

static void continue_game(void)
{
    char body[160];
    if (vault_state() == VAULT_WHOLE) {
        begin_play(START_RESTORE);
        return;
    }
    on_card(set_aside);
    note("damaged save set aside as '%s'", damaged_copy);
    if (damaged_copy[0] != '\0') {
        snprintf(body, sizeof body,
                 "The saved game is damaged.\n\nA copy is kept as 3ds/%s" DC_SUFFIX "/%s.",
                 dc_game.id, damaged_copy);
    } else {
        snprintf(body, sizeof body,
                 "The saved game is damaged and could not be moved.\n\nCheck the SD card before "
                 "trying again.");
    }
    show_text("Saved game", body, "A Back to the title", open_title);
}

/* ---- scores ---- */

#define LIST_SIZE 2400
static void read_list(bool fixed, char list[LIST_SIZE])
{
    const NewGame g = { .fixes = fixed ? dc_game.fixes : 0 };
    list[0] = '\0';
    if (dc_game.score_file[fixed] == NULL) {
        return;
    }
    run_start(START_SCORES, &g);
    run_wait_end(-1);
    if (dc_game.scores != NULL) {
        dc_game.scores(run_text(), list, LIST_SIZE);
    } else {
        snprintf(list, LIST_SIZE, "%s", run_text());
    }
}

/* The two versions play differently: a list for each, and headings when there is something in both.
 */
static void read_scores(void)
{
    static char vanilla[LIST_SIZE], fixed[LIST_SIZE], lists[2 * LIST_SIZE + 32];
    read_list(false, vanilla);
    read_list(true, fixed);
    const bool two = vanilla[0] != '\0' && fixed[0] != '\0';
    snprintf(lists, sizeof lists, two ? "VANILLA\n%s\n\nFIXED\n%s" : "%s%s", vanilla, fixed);
    show_text("Scores", lists[0] != '\0' ? lists : "No scores yet.", "B Back", open_title);
}

/* ---- the manual ---- */

static int manual_at;

static void open_manual_page(int i);
static void turn_manual(int by)
{
    open_manual_page((manual_at + by + dc_game.manual_count) % dc_game.manual_count);
}

static void open_manual_page(int i)
{
    char where[12];
    static char body[4000];
    manual_at = i;
    snprintf(body, sizeof body, "%s", dc_game.manual[i].text);
    show_text(dc_game.manual[i].title, body, "B Back", open_manual);
    snprintf(where, sizeof where, "< %d/%d >", (i + 1) % 100, dc_game.manual_count % 100);
    text_turns(where, turn_manual);
}

static void leave_manual(void)
{
    manual_at = 0;
    go_up();
}

void open_manual(void)
{
    menu_page("Manual", 1, open_manual_page, leave_manual);
    for (int i = 0; i < dc_game.manual_count; i++) {
        menu_add(&menu, dc_game.manual[i].title);
    }
    menu_place(&menu, manual_at, 0);
}

/* ---- the title ---- */

typedef struct {
    const char *label;
    void (*open)(void);
} Entry;
static const Entry entries[] = {
    { "Continue", continue_game },     { "New game", open_new_game },
    { "Scores", read_scores },         { "Manual", open_manual },
    { "Display", open_settings },      { "Game options", open_game_options },
};
#define ENTRIES ((int)(sizeof entries / sizeof *entries))
static int shown[ENTRIES];

static void choose_title(int i)
{
    entry_at = shown[i];
    entries[entry_at].open();
}

static void retry_save(int again)
{
    if (again && !vault_retry()) {
        note("no memory to save");
    }
    open_title();
}

/* The save is still in memory, so nothing is lost yet. */
static bool watch_save(const Input *in)
{
    (void)in;
    if (!vault_take_failure()) {
        return false;
    }
    note("the card refused the save");
    menu_page("Couldn't save to the SD card", 1, retry_save, NULL);
    menu_add(&menu, "Go on (turning the console off loses the save)");
    menu_add(&menu, "Try again (the card may be full or locked)");
    menu_place(&menu, 1, 0);
    return true;
}

static bool has_entry(void (*open)(void))
{
    return !(open == continue_game && vault_state() == VAULT_EMPTY)
           && !(open == read_scores && dc_game.score_file[0] == NULL)
           && !(open == open_manual && dc_game.manual_count == 0)
           && !(open == open_game_options && !has_game_options());
}

void open_title(void)
{
    static char go_on[32];
    const bool vanilla = vault_state() == VAULT_WHOLE && dc_game.fixes != 0 && vault_fixes() == 0;
    int cursor = 0;
    app.in_game = false;
    const char *title = dc_game.title;
    menu_page(title, 1, choose_title, NULL);
    menu_first(watch_save);
    snprintf(go_on, sizeof go_on, "Continue%s", vanilla ? " (vanilla)" : "");
    for (int i = 0; i < ENTRIES; i++) {
        if (has_entry(entries[i].open)) {
            if (i == entry_at) {
                cursor = menu.count;
            }
            shown[menu.count] = i;
            menu_add(&menu, i == 0 ? go_on : entries[i].label);
        }
    }
    menu_place(&menu, cursor, 0);
    show_picture(&dc_game.title_art);
}
