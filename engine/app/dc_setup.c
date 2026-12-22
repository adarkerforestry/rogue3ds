/* Two pages with rows to turn through, and sliders: how the app looks, and how the game plays. A
 * row is a name of at few words and a choice of one or two, and what the chosen one does is said
 * below: for a game's own options too. */
#include <stdio.h>
#include <string.h>

#include "dc_app.h"
#include "dc_atlas.h"
#include "dc_grid.h"
#include "dc_limit.h"

typedef enum {
    SET_COLORS,
    SET_GLOW,
    SET_SYMBOLS,
    SET_CAMERA,
    SET_DEPTH,
    SET_TIED,
    SET_VERSION,
    SET_RUNNING,
    SET_OPTIONS
} Setting;
#define FIRST_OF_GAME SET_VERSION            /* from here on they are on the second page */
static bool game_page;                       /* the second one is open */
static int listed[SET_OPTIONS + OPTION_MAX]; /* what the rows of the menu are */

/* ---- sliders ---- */

#define BAR_LETTERS 10
#define BAR_X (13 * GRID_W) /* where its first letter is on the screen */
typedef struct {
    int *value;     /* from 0 to most */
    int most, step; /* step: the D-pad's */
} Slider;

/* Neon has a glow of its own: the other colors were made to look right without. */
static int *glow_set(void)
{
    ViewOptions *v = &settings.view;
    return v->palette == PALETTE_NEON ? &v->glow_neon : &v->glow_other;
}

static bool find_slider(int setting, Slider *s)
{
    ViewOptions *v = &settings.view;
    if (setting == SET_DEPTH) {
        *s = (Slider){ &v->depth, DEPTH_MOST, DEPTH_ONE };
    } else if (setting == SET_GLOW && GLOW_SLIDER) {
        *s = (Slider){ glow_set(), GLOW_MOST, 10 };
    } else {
        return false;
    }
    return true;
}

/* One step on, to a whole number of steps: 73 and 10 make 80. */
static int stepped(const Slider *s, int by)
{
    return limit((*s->value + by * s->step + s->step / 2) / s->step * s->step, 0, s->most);
}

static const char *draw_bar(const Slider *s, char bar[32])
{
    const int halves = (2 * BAR_LETTERS * *s->value) / s->most;
    for (int i = 0; i < BAR_LETTERS; i++) {
        bar[i] = halves >= 2 * i + 2 ? BOX_FULL[0] : halves > 2 * i ? BOX_HALF[0] : BOX_SHADE[0];
    }
    if (s->most == DEPTH_MOST) {
        snprintf(bar + BAR_LETTERS, 32 - BAR_LETTERS, " %d.%d", *s->value / DEPTH_ONE,
                 *s->value % DEPTH_ONE);
    } else {
        snprintf(bar + BAR_LETTERS, 32 - BAR_LETTERS, " %d%%", *s->value);
    }
    return bar;
}

/* ---- the rows ---- */

static bool offered(int setting)
{
    if (setting >= SET_OPTIONS) {
        const Option *o = &dc_game.options[setting - SET_OPTIONS];
        return strcmp(o->id, OPTION_NAME) != 0;
    }
    if (setting == SET_VERSION) { /* a game keeps the version it began with */
        return VERSION_CHOICE && dc_game.fixes != 0 && !app.in_game;
    }
    return (setting != SET_CAMERA || !dc_game.first_person)
           && (setting != SET_RUNNING || dc_game.controls->careful != NULL);
}

static const char *describe_option(int i)
{
    const Option *o = &dc_game.options[i];
    return o->type == OPTION_TEXT ? settings.text[i] : o->choice[settings.number[i]];
}

static const char *describe(int setting, char bar[32])
{
    static const char *const zooms[ZOOM_COUNT] = { "Close", "Medium", "Wide" };
    const ViewOptions *v = &settings.view;
    Slider s;
    if (find_slider(setting, &s)) {
        return draw_bar(&s, bar);
    }
    switch (setting) {
    case SET_COLORS: return palette_names[v->palette];
    case SET_GLOW: return glow_names[glow_choice(*glow_set())];
    case SET_SYMBOLS: return dc_game.look->symbols_name[v->symbols];
    case SET_CAMERA: return zooms[v->zoom];
    case SET_TIED: return v->tied ? "3D and depth" : "3D only";
    case SET_VERSION:
        if (settings.fixed) {
            return dc_game.fixed_label != NULL ? dc_game.fixed_label : "Fixed";
        }
        return dc_game.vanilla_label != NULL ? dc_game.vanilla_label : "Vanilla";
    case SET_RUNNING: return settings.careful_run ? "Yes" : "No";
    default: return describe_option(setting - SET_OPTIONS);
    }
}

static const char *name_of(int setting)
{
    static const char *const names[SET_OPTIONS] = {
        "Colors:",   "Glow:",      "Symbols:",   "Camera:",
        "3D depth:", "3D slider:", "New games:", "Run stops near things:",
    };
    return setting < SET_OPTIONS ? names[setting] : dc_game.options[setting - SET_OPTIONS].label;
}

static const char *help_of(int setting)
{
    static const char *const help[SET_OPTIONS] = {
        "With By kind, each kind of thing has its own color.",
        "Light around the letters.",
        "Walls, doors and passages drawn with lines (DOS) or letters (Unix).",
        "How close the view on the top screen is.",
        "How tall things stand. The Circle Pad moves it a little at a time.",
        "The console's slider changes the 3D and 3D depth, or only the 3D.",
        "With the original's bugs repaired, or with them all.",
        "Stop beside doors and items and where a passage forks, or run past.",
    };
    return setting < SET_OPTIONS ? help[setting] : dc_game.options[setting - SET_OPTIONS].help;
}

static void cycle(int *value, int by, int count) { *value = (*value + by + count) % count; }

static void turn_glow(int by)
{
    int choice = glow_choice(*glow_set());
    cycle(&choice, by, GLOW_COUNT);
    *glow_set() = glow_percent[choice];
}

static void change_option(int i, int by)
{
    const Option *o = &dc_game.options[i];
    char hint[16];
    if (o->type != OPTION_TEXT) {
        cycle(&settings.number[i], by, option_choices(o));
    } else if (by > 0) {
        snprintf(hint, sizeof hint, "%.*s", (int)strcspn(o->label, ":"), o->label);
        plat_ask_text(hint, settings.text[i], false, settings.text[i], sizeof settings.text[i]);
    }
}

static void fill_settings(int cursor, int top);

/* by is 1 for the next choice and -1 for the one before. */
static void turn_setting(int item, int by)
{
    ViewOptions *v = &settings.view;
    const int setting = listed[item];
    Slider s;
    if (find_slider(setting, &s)) {
        *s.value = *s.value == s.most ? 0 : stepped(&s, by);
    } else {
        switch (setting) {
        case SET_COLORS: cycle(&v->palette, by, palette_count()); break;
        case SET_GLOW: turn_glow(by); break;
        case SET_SYMBOLS: cycle(&v->symbols, by, 2); break;
        case SET_CAMERA: cycle(&v->zoom, by, ZOOM_COUNT); break;
        case SET_TIED: v->tied = !v->tied; break;
        case SET_VERSION: settings.fixed = !settings.fixed; break;
        case SET_RUNNING: settings.careful_run = !settings.careful_run; break;
        default: change_option(setting - SET_OPTIONS, by); break;
        }
    }
    settings_save();
    fill_settings(item, menu.top);
}

static void choose_setting(int item) { turn_setting(item, 1); }

/* ---- moving a slider ---- */

static bool
    unsaved; /* while the Circle Pad still moves one: the card needn't have every step of it */

static void save_moved(void)
{
    if (unsaved) {
        settings_save();
    }
    unsaved = false;
}

static void leave_settings(void)
{
    save_moved();
    go_up();
}

/* The row with the bar that is touched, or that the cursor is on. */
static int row_in_hand(const PlatInput *pad)
{
    const int line = (pad->touch_y + 4) / GRID_H;
    if (!pad->touch) {
        return menu.cursor;
    }
    for (int row = 0; row < menu.count && pad->touch_x >= BAR_X - GRID_W; row++) {
        const Area a = menu_area(&menu, row);
        if (a.w > 0 && line >= a.y && line < a.y + 2) {
            return row;
        }
    }
    return MENU_NONE;
}

/* The D-pad moves it by a step and rounds, a touch to the letter under it, and the Circle Pad by
 * the smallest amount for as long as it is held. */
static int moved_to(const Slider *s, const Input *in)
{
    static float rest;
    const PlatInput *pad = &in->pad;
    const uint32_t tapped = in->pressed & (PAD_LEFT | PAD_RIGHT);
    if (pad->touch) {
        return (pad->touch_x - BAR_X + GRID_W / 2) / GRID_W * (s->most / BAR_LETTERS);
    }
    if (!pad->stick) {
        return tapped ? stepped(s, tapped & PAD_LEFT ? -1 : 1) : *s->value;
    }
    if (tapped) { /* a tap is the smallest amount */
        rest = pad->x < 0 ? -1.0f : 1.0f;
    }
    return *s->value + pad_drift(&rest, pad->x, in->ms);
}

static bool step_slider(const Input *in)
{
    Slider s;
    const int row = row_in_hand(&in->pad);
    const bool sideways = in->held & (PAD_LEFT | PAD_RIGHT),
               on_slider = row >= 0 && find_slider(listed[row], &s);
    if (!in->pad.stick || !sideways) {
        save_moved();
    }
    if (!on_slider || (!in->pad.touch && !sideways)) {
        return false;
    }
    const int value = limit(moved_to(&s, in), 0, s.most);
    if (value != *s.value) {
        *s.value = value;
        unsaved = true;
        fill_settings(row, menu.top);
    }
    return true;
}

static void fill_settings(int cursor, int top)
{
    static char labels[SET_OPTIONS + OPTION_MAX][48];
    static const char *help[SET_OPTIONS + OPTION_MAX];
    char bar[32];
    menu_page(game_page ? "Game options" : "Display", 1, choose_setting, leave_settings);
    menu_turns(turn_setting);
    menu_first(step_slider);
    menu.help = help;
    for (int i = game_page ? FIRST_OF_GAME : 0;
         i < (game_page ? SET_OPTIONS + dc_game.option_count : FIRST_OF_GAME); i++) {
        if (offered(i)) {
            snprintf(labels[i], sizeof labels[i], "%-*s%s", game_page ? 23 : 11, name_of(i),
                     describe(i, bar));
            listed[menu.count] = i;
            help[menu.count] = help_of(i);
            menu_add(&menu, labels[i]);
        }
    }
    menu_place(&menu, cursor, top);
}

static void open_page(bool of_game)
{
    game_page = of_game;
    fill_settings(0, 0);
}

void open_settings(void) { open_page(false); }
void open_game_options(void) { open_page(true); }

bool has_game_options(void)
{
    for (int i = FIRST_OF_GAME; i < SET_OPTIONS + dc_game.option_count; i++) {
        if (offered(i)) {
            return true;
        }
    }
    return false;
}
