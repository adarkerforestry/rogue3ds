/* Rogue 5.4.4 on the engine: what its screen and variables mean, and which keys do what. */
#include <ctype.h>
#include <stdlib.h>
#include <string.h>

#include "dc_atlas.h"
#include "dc_from_term.h"
#include "dc_host.h"
#include "rogue_port.h"
#include "rogue_h.h"

int rogue_main(int argc, char **argv, char **envp);
int rogue_write_save(FILE *out);

#define MAP_COLS 80
#define MAP_ROWS 22 /* below the message, above the status */
#define ROW_STATUS 23
#define ROW_CONGRATULATIONS 9 /* of the winning page; large letters made of @ are above it */

static bool on_map(void) { return strncmp(term_row(ROW_STATUS), "Level: ", 7) == 0; }

/* ---- questions ---- */

static const Prompt questions[] = {
    { "* for list)", ASK_CHOICE },
    { "irection", ASK_DIRECTION },
    { "eally quit?", ASK_YES_NO },
    { "nswer Y or N", ASK_YES_NO },
    { "or right ring?", ASK_KEY },
    { "or right hand?", ASK_KEY },
    { "L or R", ASK_KEY },
    { "all it", ASK_TEXT },
    { "want identified?", ASK_SYMBOL },
    { "want help for", ASK_SYMBOL },
    { "wish to inventory", ASK_SYMBOL },
    { "* for all)", ASK_SYMBOL },
    { NULL, ASK_COMMAND },
};

static Ask question_now(void)
{
    if (term_row_has(0, "--More--")) {
        return ASK_MORE;
    }
    if (!on_map() && (term_row_of("--Press space") >= 0 || term_row_of("[Press return") >= 0)) {
        return ASK_PAGE;
    }
    /* A question leaves the cursor after it on the top row; otherwise it sits on the player. */
    return term_cursor_row() == 0 ? term_ask(0, questions, ASK_COMMAND) : ASK_COMMAND;
}

/* "which object do you want to quaff? (* for list): " or, with short messages, "quaff what? ..." */
static void item_question(char *out, size_t size)
{
    const char *row = term_row(0), *verb = strstr(row, "want to ");
    verb = verb != NULL ? verb + 8 : row;
    size_t n = strcspn(verb, "?(");
    const char *what = strstr(verb, " what");
    if (what != NULL && what < verb + n) {
        n = (size_t)(what - verb);
    }
    snprintf(out, size, "%.*s what?", (int)n, verb);
    out[0] = (char)toupper((uint8_t)out[0]);
}

static bool ends_with_letter(const char *text, size_t n) /* "... (a)", of the pack */
{
    return n > 4 && text[n - 1] == ')' && islower((uint8_t)text[n - 2])
           && memcmp(text + n - 4, " (", 2) == 0;
}

/* The top row, without what only made sense on a keyboard. An answered question can stay there, and
 * is no news. */
static void message(char *out, size_t size, bool asking)
{
    static const char *const answered[] = {
        "* for list)",     "* for all)", "irection?", "irection:",
        "want to call it", "call it:",   "ile name:",
    };
    static const struct {
        const char *theirs, *ours;
    } words[] = {
        { "ou haven't typed a command yet", "There is nothing to repeat yet" },
        { "lease type L or R", "Left hand or right hand?" },
        { "L or R", "Left hand or right hand?" },
        { "eally quit?", "Give up? This ends the game for good." },
    };
    const char *row = term_row(0);
    for (size_t i = 0; i < sizeof words / sizeof *words; i++) {
        if (strstr(row, words[i].theirs) != NULL) {
            snprintf(out, size, "%s", words[i].ours);
            return;
        }
    }
    for (size_t i = 0; i < sizeof answered / sizeof *answered && !asking; i++) {
        if (strstr(row, answered[i]) != NULL) {
            return;
        }
    }
    const char *more = strstr(row, "--More--");
    size_t n = more != NULL ? (size_t)(more - row) : strlen(row);
    while (n > 0 && row[n - 1] == ' ') {
        n--;
    }
    snprintf(out, size, "%.*s", (int)(ends_with_letter(row, n) ? n - 4 : n), row);
    char *letter = strstr(out, "wearing ");
    if (letter != NULL && islower((uint8_t)letter[8]) && letter[9] == ')' && letter[10] == ' ') {
        memmove(letter + 8, letter + 11, strlen(letter + 11) + 1);
    }
}

/* ---- what the player sees ---- */

static void look_at_status(View *v)
{
    static const char *const hunger[] = { "", "Hungry", "Weak", "Faint" };
    const int worn = cur_armor != NULL ? cur_armor->o_arm : pstats.s_arm;
    v->hp = pstats.s_hpt < 0 ? 0 : pstats.s_hpt;
    v->hp_most = max_hp;
    v->bar[0] = (Bar){ "HP", v->hp, max_hp, KIND_NONE };
    snprintf(v->place, sizeof v->place, "Level %d", level);
    snprintf(v->badge[0], sizeof v->badge[0], "%s", hunger[hungry_state]);
    snprintf(v->right[0], sizeof v->right[0], "$%d", purse);
    snprintf(v->left, sizeof v->left, "Str %d(%d)  Arm %d", pstats.s_str, max_stats.s_str,
             10 - worn);
    snprintf(v->right[1], sizeof v->right[1], "Exp %d/%d", pstats.s_lvl, pstats.s_exp);
}

static bool monster_in_sight(const Map *m)
{
    for (int i = 0; i < m->width * m->height; i++) {
        if (isupper(m->cell[i].ch)) {
            return true;
        }
    }
    return false;
}

static bool stands(int ch) { return ch == '@' || isupper(ch); }

static void look_at_map(View *v)
{
    static const TermPart level_part = {
        .row = 1, .width = MAP_COLS, .height = MAP_ROWS, .hero = '@', .stands = stands
    };
    Map *m = &v->map;
    if (m->width != MAP_COLS || m->level != level) {
        map_clear(m, MAP_COLS, MAP_ROWS);
        m->level = level;
    }
    TermPart part = level_part;
    part.only_found = !on_map(); /* magic shows what it found on an empty screen */
    if (part.only_found && v->ask != ASK_MORE) {
        v->shows = SHOWS_PAGE;
        return;
    }
    term_map(m, &part, 0, 0);
    /* A saved game can go on in a doorway, where nobody has seen the door yet. */
    MapCell *here = m->hero_x >= 0 ? map_at(m, m->hero_x, m->hero_y) : NULL;
    if (here != NULL && here->under == 0 && chat(m->hero_y + 1, m->hero_x) == DOOR) {
        here->under = DOOR;
    }
}

/* The words on the gravestone: its rows have the name, the gold, what it was and the year. */
static void look_at_grave(View *v)
{
    char *const words[] = { v->grave.name, v->grave.lines[0], v->grave.lines[1], v->grave.lines[2],
                            v->grave.lines[3] };
    v->shows = SHOWS_GRAVE;
    v->bar[0].value = v->hp = 0; /* Rogue writes neither the last blow nor what it left you with */
    for (int i = 0; i < 5; i++) {
        const char *row = term_row(14 + i);
        const char *from = strchr(row, '|'), *to = strrchr(row, '|');
        if (from == NULL || to <= from) {
            continue;
        }
        from += 1 + strspn(from + 1, " *");
        while (to > from && (to[-1] == ' ' || to[-1] == '*')) {
            to--;
        }
        snprintf(words[i], sizeof v->grave.lines[0], "%s%.*s", i == 1 ? "$" : "", (int)(to - from),
                 from);
    }
}

/* "a)   320  A mace" on the page that sells everything, without its heading. */
static void sold_text(View *v)
{
    size_t n = 0;
    for (int y = 1; y < LINES; y++) {
        int worth;
        char item[MAP_COLS + 1];
        const char *row = term_row(y);
        if (sscanf(row + (isalpha((uint8_t)row[0]) ? 2 : 0), " %d %80[^\n]", &worth, item) == 2) {
            n += (size_t)snprintf(v->page + n, sizeof v->page - n, "%s$%d  %s", n > 0 ? "\n" : "",
                                  worth, item);
        }
    }
}

static void look_at_page(View *v)
{
    v->answer = term_row_of("[Press return") >= 0 ? '\n' : ' ';
    if (term_row_has(12, "PEACE")) {
        look_at_grave(v);
        return;
    }
    const bool won = term_row_has(ROW_CONGRATULATIONS, "Congratulations"),
               sold = term_row_has(0, "Worth  Item");
    snprintf(v->page_title, sizeof v->page_title,
             won    ? "You made it!"
             : sold ? "Sold at home"
                    : "");
    if (won) {
        v->shows = SHOWS_WIN;
    }
    if (sold) {
        sold_text(v);
    } else {
        term_page(v, won ? ROW_CONGRATULATIONS : 0, LINES - 1, "Press ");
    }
}

static void look_at(View *v)
{
    v->ask = question_now();
    look_at_status(v);
    look_at_map(v);
    if (!v->asking) {
        return;
    }
    v->is_question = v->ask != ASK_COMMAND && v->ask != ASK_MORE;
    message(v->message, sizeof v->message, v->is_question);
    v->calm = v->message[0] == '\0' && !monster_in_sight(&v->map);
    const Map *m = &v->map;
    v->here = m->hero_x >= 0 && m->cell[m->hero_y * m->width + m->hero_x].under == STAIRS ? '>' : 0;
    rogue_pack(&v->pack);
    snprintf(v->question, sizeof v->question, "%.59s", v->message);
    if (v->ask == ASK_PAGE) {
        look_at_page(v);
    }
    if (v->ask == ASK_CHOICE) {
        item_question(v->question, sizeof v->question);
        rogue_choices(v->question, &v->list);
    } else if (v->ask == ASK_KEY) {
        list_add(&v->list, 'l', "Left hand");
        list_add(&v->list, 'r', "Right hand");
    }
}

/* ---- running it ---- */

static int run(DcStart start)
{
    extern char **environ;
    static char program[] = "rogue", restore[] = "-r", scores[] = "-s";
    char *argv[] = { program,
                     start == START_RESTORE  ? restore
                     : start == START_SCORES ? scores
                                             : NULL,
                     NULL };
    return rogue_main(start == START_NEW ? 1 : 2, argv, environ);
}

static bool write_save(FILE *out) { return rogue_write_save(out) == 0; }

/* What Rogue makes of the name that was typed: a comma ends it at the start, and the page takes
 * some signs for keys. */
static void wanted_fruit(char out[OPTION_TEXT_MAX])
{
    size_t n = 0;
    for (const char *c = option_text("fruit"); *c; c++) {
        if (isprint((uint8_t)*c) && *c != ',' && !(n == 0 && strchr("-~ ", *c) != NULL)) {
            out[n++] = *c;
        }
    }
    out[n] = '\0';
    if (n == 0) {
        snprintf(out, OPTION_TEXT_MAX, "slime-mold");
    }
}

/* The options Rogue reads when it starts. */
static void start_line(char *out, size_t size)
{
    char name[OPTION_TEXT_MAX];
    wanted_fruit(name);
    const bool own_fruit = strcmp(name, "slime-mold") != 0;
    snprintf(out, size, "%s%s%s%s%s%s%s%s", option_number("brief") ? "terse," : "",
             option_number("ends") ? "jump," : "", option_number("lamp") ? "" : "noseefloor,",
             option_number("turns") ? "passgo," : "", option_number("stone") ? "" : "notombstone,",
             option_number("lists") ? "inven=slow," : "", own_fruit ? "fruit=" : "",
             own_fruit ? name : "");
}

static bool catch_up(char *keys, size_t size)
{
    /* The page after "really quit?" says what the score list repeats, and the end asks once more.
     */
    if (isendwin() || term_row_has(LINES - 2, "You quit with ")) {
        snprintf(keys, size, "\n");
        return true;
    }
    const bool wanted[] = { option_number("brief"), option_number("ends"), option_number("lamp"),
                            option_number("turns"), option_number("stone") };
    const bool theirs[] = { terse, jump, see_floor, passgo, tombstone };
    /* Rogue's third way writes a list over the map, where the map on our screens can't have it. */
    const int lists = option_number("lists") ? INV_SLOW : INV_CLEAR;
    char name[OPTION_TEXT_MAX];
    wanted_fruit(name);
    if ((memcmp(wanted, theirs, sizeof wanted) == 0 && lists == inv_type
         && strcmp(name, fruit) == 0)
        || question_now() != ASK_COMMAND) {
        return false;
    }
    /* Enter passes by what isn't ours: flushing typeahead (nothing is typed ahead here) and the
     * hero's name. The space leaves the page. A press gets lost while these are typed, so the
     * fruit's name is only there when it is new. */
    const int n = snprintf(keys, size, "o%c\n%c%c%c%c%c", "ft"[wanted[0]], "ft"[wanted[1]],
                           "ft"[wanted[2]], "ft"[wanted[3]], "ft"[wanted[4]], "osc"[lists]);
    snprintf(keys + n, size - (size_t)n, strcmp(name, fruit) != 0 ? "\n%s\n\033 " : "\033 ", name);
    return true;
}

/* Only what is about the end: no greeting, and no headings with nothing below them. */
static void scores(const char *printed, char *out, size_t size)
{
    static const char heading[] = "   Score Name";
    const char *greeting = strstr(printed, "dig the dungeon...");
    size_t n = 0;
    out[0] = '\0';
    if (!tombstone
        && strncmp(term_row(LINES - 2), "Killed by ", 10) == 0) { /* no grave has said it */
        const char *row = term_row(LINES - 2);
        size_t length = strlen(row);
        while (length > 0 && row[length - 1] == ' ') {
            length--;
        }
        n = (size_t)snprintf(out, size, "%.*s.\n\n", (int)length, row);
    }
    if (greeting != NULL) {
        printed = greeting + strlen("dig the dungeon...");
    }
    while (*printed) {
        const int length = (int)strcspn(printed, "\r\n");
        const char *after = printed + length + (printed[length] != '\0');
        const bool empty_list = strncmp(printed, "Top ", 4) == 0
                                && strncmp(after, heading, sizeof heading - 1) == 0
                                && strstr(after, "\n 1 ") == NULL;
        if (empty_list) {
            after += strcspn(after, "\n");
        } else if (strncmp(printed, "[Press return", 13) != 0 && (length > 0 || n > 0)
                   && n + (size_t)length + 2 < size) {
            n += (size_t)snprintf(out + n, size - n, "%.*s\n", length, printed);
        }
        printed = after;
    }
    while (n > 0 && out[n - 1] == '\n') {
        out[--n] = '\0';
    }
}

/* ---- tables ---- */

/* A string for each row. */
/* clang-format off */
static const char *const title[] = {
    "----------------------------",
    "|..........................|",
    "|...%........@........?....|",
    "|..........................|",
    "|.RRR   OO   GGG U  U EEEE.|",
    "|.R  R O  O G    U  U E....|",
    "|.RRR..O..O.G.GG.U..U.EEE..|",
    "|.R.R..O..O.G..G.U..U.E....|",
    "|.R..R..OO...GGG..UU..EEEE.|",
    "|..........................|",
    "|.........!.......*........|",
    "|..........................|",
    "-------+--------------------",
};
static const char *const winning[] = {
    "----------------------------",
    "|.*......................*.|",
    "|...Y   Y   OOO   U   U....|",
    "|....Y Y   O   O  U   U....|",
    "|.....Y....O...O..U...U....|",
    "|.....Y.....OOO....UUU.....|",
    "|.............@............|",
    "|...W   W  III  N   N  !!..|",
    "|...W   W   I   NN  N  !!..|",
    "|...W W W   I   N N N......|",
    "|....W W   III  N  NN  !!..|",
    "|.*......................*.|",
    "-------+--------------------",
};
/* clang-format on */
static void win_art(Picture *out)
{
    *out = (Picture){ winning, sizeof winning / sizeof *winning, 0, 0 };
}

static const SymbolRule symbols[] = {
    { ".", KIND_FLOOR, TILE_NONE },   { "#", KIND_PASSAGE, TILE_SHADE },
    { "+", KIND_DOOR, TILE_CROSS },   { "%", KIND_STAIRS, TILE_NONE },
    { "^", KIND_TRAP, TILE_NONE },    { "*", KIND_GOLD, TILE_NONE },
    { "|-", KIND_WALL, TILE_JOINED }, { "@", KIND_HERO, TILE_NONE },
    { NULL, KIND_NONE, TILE_NONE },
};
static const DcLook rogue_look = {
    .kinds = rogue_kinds,
    .rules = symbols,
    .letters = KIND_MONSTER,
    .others = KIND_ITEM,
    .symbols_name = { "DOS", "Unix" },
    .pictures_first = true,
};

static const Controls controls = {
    .way = "kulnjbhy",
    .run = "%D",
    .careful = "%^",
    .fight = "f%d",
    .rest = { "Rest", ".", "You rest" },
    .search = { "Search", "s", "You search" },
    .repeat = "a",
    .travel = { { ">", "%" }, { "<", "%" } },
    .refused = "appears to be cursed",
};
/* Most used first, and what belongs together in one row. */
static const Action actions[] = {
    { "Search", "s", "You search" }, { "Rest", ".", "You rest" }, { "Fight", "f", NULL },
    { "Throw", "t", NULL },          { "Zap", "z", NULL },        { "Eat", "e", NULL },
    { "Quaff", "q", NULL },          { "Read", "r", NULL },       { "Drop", "d", NULL },
    { "Pick up", ",", NULL },        { "Step over", "m", NULL },  { "Check trap", "^", NULL },
    { "Go down", ">", NULL },        { "Go up", "<", NULL },      { "Repeat", "%r", NULL },
};
/* Escape first: with a message up, Rogue's pages lose their first line, in the original too. */
static const char *explain(int symbol)
{
    static const struct {
        char symbol;
        const char *what;
    } known[] = {
        { '@', "you" },
        { '.', "the floor of a room" },
        { '#', "a passage" },
        { '+', "a door" },
        { '%', "a staircase" },
        { '^', "a trap" },
        { '*', "gold" },
        { '-', "a wall of a room" },
        { '|', "a wall of a room" },
        { ':', "food" },
        { '!', "a potion" },
        { '?', "a scroll" },
        { ')', "a weapon" },
        { ']', "a piece of armor" },
        { '/', "a wand or staff" },
        { '=', "a ring" },
        { ',', "the Amulet of Yendor" },
        { '$', "something magic that was detected" },
    };
    if (isupper(symbol)) {
        static char monster[32];
        char *name = monsters[symbol - 'A'].m_name;
        snprintf(monster, sizeof monster, "a%s %s", vowelstr(name), name);
        return monster;
    }
    for (size_t i = 0; i < sizeof known / sizeof *known; i++) {
        if (known[i].symbol == symbol) {
            return known[i].what;
        }
    }
    return "nothing known";
}

static const Action lookups[] = { { "Discoveries", "\033%;D*", NULL } };

static const Option options[] = {
    { "turns",
      "Run turns corners:",
      OPTION_CHOICE,
      { "No", "Yes" },
      "1",
      "Follow a passage around its bends, or stop at each one." },
    { "ends",
      "Run shows each step:",
      OPTION_CHOICE,
      { "Yes", "No" },
      "0",
      "See yourself run, or jump straight to where the run ends." },
    { "lamp",
      "Floor in dark rooms:",
      OPTION_CHOICE,
      { "Hide", "Show" },
      "1",
      "The floor your lamp lights up around you. Level 1 has no dark rooms." },
    { "brief",
      "Log messages:",
      OPTION_CHOICE,
      { "Full", "Short" },
      "0",
      "Whole sentences, or as few words as possible." },
    { "lists",
      "Discoveries list:",
      OPTION_CHOICE,
      { "One page", "Line by line" },
      "0",
      "How Rogue shows what you have found out about items." },
    { "stone",
      "Tombstone:",
      OPTION_CHOICE,
      { "Hide", "Show" },
      "1",
      "The drawing of your grave when you die." },
    { "name", "Name:", OPTION_TEXT, { NULL }, "Rodney", NULL },
    { "fruit",
      "Fruit:",
      OPTION_TEXT,
      { NULL },
      "slime-mold",
      "Some of the food you find is this fruit. A picks its name." },
};
#define COUNT(list) ((int)(sizeof(list) / sizeof *(list)))

const DcGame dc_game = {
    .id = "rogue",
    .title = "Rogue",
    .version = "5.4.4",
    .fixes = 1,
    .save_format = &dc_save_rogue,
    .save_file = "rogue.save",
    .score_file = { "rogue.scr", "fixed.scr" },
    .rows = 24,
    .cols = 80,
    .look = &rogue_look,
    .title_art = { title, COUNT(title), 0, 0 },
    .controls = &controls,
    .actions = actions,
    .action_count = COUNT(actions),
    .slots = rogue_slots,
    .lookups = lookups,
    .lookup_count = COUNT(lookups),
    .symbols = "@.#+%^*-|:!?)]/=,$ABCDEFGHIJKLMNOPQRSTUVWXYZ",
    .give_up = "Q",
    .options = options,
    .option_count = COUNT(options),
    .manual = rogue_manual,
    .manual_count = ROGUE_MANUAL_PAGES,
    .run = run,
    .look_at = look_at,
    .save = write_save,
    .start_line = start_line,
    .options_name = "ROGUEOPTS",
    .item_actions = rogue_item_actions,
    .gear_keys = rogue_gear_keys,
    .explain = explain,
    .catch_up = catch_up,
    .scores = scores,
    .win_art = win_art,
};
