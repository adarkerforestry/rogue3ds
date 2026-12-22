/* The menus that belong to the game: what to do, the pack, what is worn, what is known, and the way
 * out. */
#include <stdio.h>
#include <string.h>

#include "dc_app.h"
#include "dc_grid.h"

static struct {
    Tab tab; /* the last one that was open */
    int cursor[TAB_COUNT], top[TAB_COUNT];
} open;

void forget_tabs(void) { memset(&open, 0, sizeof open); }

static ListItem item; /* the one whose actions are shown */
static Action item_action[ITEM_ACTIONS];

static void keep_place(void)
{
    open.cursor[open.tab] = menu.cursor;
    open.top[open.tab] = menu.top;
}

static void close_tab(void)
{
    keep_place();
    back_to_game();
}

void open_game_tab(void) { open_tab(open.tab); }

/* Turning to another tab, or closing this one by its own name. */
static bool step_tabs(const Input *in)
{
    Tab to = TAB_NONE;
    if (in->pad.touch && in->pad.touch_y >= TABS_Y) {
        to = tab_at(in->pad.touch_x);
    } else if (in->pressed & (PAD_L | PAD_R)) {
        to = (Tab)((open.tab + (in->pressed & PAD_L ? TAB_COUNT - 1 : 1)) % TAB_COUNT);
    }
    if (to == TAB_NONE) {
        return false;
    }
    keep_place();
    if (to == open.tab) {
        back_to_game();
    } else {
        open_tab(to);
    }
    return true;
}

static void choose_action(int i)
{
    keep_place();
    act(&dc_game.actions[i], 0);
}

static void choose_item_action(int i) { act(&item_action[i], item.key); }

static void open_item(const ListItem *chosen)
{
    item = *chosen;
    menu_page(item.text, 1, choose_item_action, open_game_tab);
    menu.empty = "There is nothing to do with it.";
    const int count = dc_game.item_actions(&item, item_action);
    for (int i = 0; i < count; i++) {
        menu_add(&menu, item_action[i].label);
    }
}

static void choose_item(int i)
{
    keep_place();
    open_item(&app.game.pack.item[i]);
}

/* The gear tab: what could be worn on the left, and the places on the right with what is there. */
#define SLOTS_MAX 12
static struct {
    int spare[LIST_MAX], spares;
    int in_slot[SLOTS_MAX], slots; /* a place in the pack, or -1 */
    char label[SLOTS_MAX][sizeof item.text + 16];
} gear;

static void choose_gear(int i)
{
    keep_place();
    const int at = i < gear.spares ? gear.spare[i] : gear.in_slot[i - gear.spares];
    if (at < 0) {
        return;
    }
    const ListItem *chosen = &app.game.pack.item[at];
    const char *keys = dc_game.gear_keys != NULL ? dc_game.gear_keys(&app.game, chosen) : NULL;
    if (keys == NULL) {
        open_item(chosen);
    } else {
        act(&(Action){ .keys = keys }, chosen->key);
    }
}

static int worn_at(const List *pack, int slot)
{
    for (int i = 0; i < pack->count; i++) {
        if (pack->item[i].slot == slot + 1) {
            return i;
        }
    }
    return -1;
}

static void fill_gear(void)
{
    const List *pack = &app.game.pack;
    const char *none = dc_game.slot_empty != NULL ? dc_game.slot_empty : "none";
    menu.empty = "Nothing else to wear or wield.";
    menu.beside_title = "In use";
    gear.spares = gear.slots = 0;
    for (int i = 0; i < pack->count; i++) {
        if (pack->item[i].slot == 0 && pack->item[i].wears != 0) {
            gear.spare[gear.spares++] = i;
            menu_add(&menu, pack->item[i].text);
        }
    }
    for (int slot = 0; slot < SLOTS_MAX && dc_game.slots[slot] != NULL; slot++) {
        const int at = gear.in_slot[slot] = worn_at(pack, slot);
        snprintf(gear.label[slot], sizeof gear.label[slot], "%s: %s", dc_game.slots[slot],
                 at >= 0 ? pack->item[at].text : none);
        menu_add(&menu, gear.label[slot]);
        gear.slots++;
    }
    menu.beside = gear.slots;
}

/* The info tab: the journal, the game's own pages, and the app's. */
static void open_symbols(const char *title, int cursor);

static void choose_info(int i)
{
    static char text[LOG_TEXT_MAX];
    keep_place();
    if (i > 0 && i <= dc_game.lookup_count) {
        act(&dc_game.lookups[i - 1], 0);
        return;
    }
    if (i == 0) {
        log_text(&journal, text, sizeof text);
        show_text("Log", text[0] ? text : "Nothing has happened yet.", "B Back", open_game_tab);
        text_at_end();
    } else if (i == dc_game.lookup_count + 1 && dc_game.symbols != NULL) {
        open_symbols("What's that?", 0);
    } else {
        open_manual();
    }
}

static void choose_symbol(int i)
{
    char title[64];
    snprintf(title, sizeof title, "%s is %s", menu.label[i],
             dc_game.explain((uint8_t)dc_game.symbols[i]));
    open_symbols(title, i);
}

void symbol_page(const char *title, const char *symbols, void (*choose)(int), void (*back)(void))
{
    static char labels[MENU_ITEMS][2];
    menu_page(title, 8, choose, back);
    for (int i = 0; i < MENU_ITEMS && symbols[i]; i++) {
        labels[i][0] = (char)symbol_shown(settings.view.symbols, (uint8_t)symbols[i]);
        menu_add(&menu, labels[i]);
    }
}

static void open_symbols(const char *title, int cursor)
{
    symbol_page(title, dc_game.symbols, choose_symbol, open_game_tab);
    menu_place(&menu, cursor, 0);
}

static void choose_system(int i)
{
    keep_place();
    if (!has_game_options() && i > 0) {
        i++;
    }
    if (i == 0) {
        open_settings();
    } else if (i == 1) {
        open_game_options();
    } else if (i == 2 && dc_game.save != NULL) {
        save_and_quit();
    } else {
        act(&(Action){ .keys = dc_game.give_up }, 0); /* the game asks whether you are sure */
    }
}

/* Only while the game waits for a command. */
void open_tab(Tab wanted)
{
    static const char *const titles[TAB_COUNT] = { "Act", "Items", "In the pack", "Info", "Menu" };
    static void (*const choose[TAB_COUNT])(int) = { choose_action, choose_item, choose_gear,
                                                    choose_info, choose_system };
    open.tab = wanted;
    menu_page(titles[wanted], wanted == TAB_ACT ? 2 : 1, choose[wanted], close_tab);
    menu_first(step_tabs);
    menu.tab = wanted;
    switch (wanted) {
    case TAB_ACT:
        for (int i = 0; i < dc_game.action_count; i++) {
            menu_add(&menu, dc_game.actions[i].label);
        }
        break;
    case TAB_ITEMS:
        menu.empty = "Your pack is empty.";
        for (int i = 0; i < app.game.pack.count; i++) {
            menu_add(&menu, app.game.pack.item[i].text);
        }
        break;
    case TAB_GEAR: fill_gear(); break;
    case TAB_INFO:
        menu_add(&menu, "Log");
        for (int i = 0; i < dc_game.lookup_count; i++) {
            menu_add(&menu, dc_game.lookups[i].label);
        }
        if (dc_game.symbols != NULL) {
            menu_add(&menu, "What's that?");
        }
        menu_add(&menu, "Manual");
        break;
    default:
        menu_add(&menu, "Display");
        if (has_game_options()) {
            menu_add(&menu, "Game options");
        }
        if (dc_game.save != NULL) {
            menu_add(&menu, "Save and quit");
        }
        if (dc_game.give_up != NULL) {
            menu_add(&menu, "Give up");
        }
    }
    menu_place(&menu, open.cursor[wanted], open.top[wanted]);
}
