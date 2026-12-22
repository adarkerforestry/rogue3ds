/* What a game is made of. One `const DcGame dc_game` is all that the app needs. docs/PORTING.md
 * explains it. */
#ifndef DC_GAME_H
#define DC_GAME_H

#include <stdio.h>

#include "dc_host.h"
#include "dc_look.h"
#include "dc_save.h"
#include "dc_view.h"

typedef enum { START_NEW, START_RESTORE, START_SCORES } DcStart;

/* Keys as text. "%r" alone does the last thing again. Otherwise %d stands for the direction's key,
 * %D for its capital, %^ for it with Ctrl, %c for the item it is about, %; begins another command,
 * %% is a %, and everything else stands for itself. A command's first key waits until the game asks
 * for one; the rest is dropped when the game no longer asks. */
typedef struct {
    const char *label;
    const char *keys;
    const char
        *remark; /* said when the game says nothing: "You rest"; may be NULL. Repeats are counted */
} Action;

typedef struct {
    const char *way;     /* the 8 direction keys, clockwise from north: "kulnjbhy" */
    const char *run;     /* B and a direction; NULL for none */
    const char *careful; /* the same for a run that stops next to things; NULL when there is only
                            one kind */
    const char *fight;   /* L and a direction; NULL for none */
    const char *(*smart)(const View *view,
                         int way); /* the same when it depends on what is there; or NULL */
    Action rest, search;           /* A away from the stairs, and X */
    const char *repeat; /* the game's own "again" command; NULL when the app has to type it anew */
    int yes, no;        /* 0: y and n */
    struct {
        const char *keys, *symbols;
    } travel[2];    /* a command that first walks to one of these, if a way is
                     * known: ">" and "%" */
    bool four_ways; /* no slanted steps */
    const char
        *refused; /* a message with this in it: the commands after a %; are dropped; may be NULL */
} Controls;

typedef enum { OPTION_CHOICE, OPTION_TEXT } OptionType;
typedef struct {
    const char *id;    /* in settings.txt, lower case, at most 15 letters */
    const char *label; /* at most 22 letters, with its colon */
    OptionType type;
    const char *choice[6]; /* for OPTION_CHOICE, up to a NULL */
    const char *initial;   /* a number for OPTION_CHOICE */
    const char *help;      /* what it does, in two lines of 36 letters; NULL for the hero's name */
} Option;
/* The text with this id is the hero's name. A new game begins by asking for it, so no page lists
 * it. */
#define OPTION_NAME "name"
#define OPTION_MAX 14
#define OPTION_TEXT_MAX 24

typedef struct {
    const char *title, *text;
} ManualPage;

/* Letters laid out as a picture for the title: spaces are left out, anything else is a map symbol.
 */
typedef struct {
    const char *const *row;
    int rows;
    float center_x, center_y; /* in squares; 0 and 0 for the middle */
} Picture;

#define ITEM_ACTIONS 10

typedef struct DcGame {
    const char *id; /* the folder on the card, sdmc:/3ds/<id> */
    const char *title;
    const char *version; /* the original's */
    int fixes;           /* the current set of fixes; 0 when there is only the original game */
    const char *vanilla_label, *fixed_label; /* among the Game options; NULL for the usual words */

    const DcSaveFormat *save_format;
    const char *save_file;
    const char
        *score_file[2]; /* of the original and of the fixed version; NULL without a score list */

    const HostFile *files; /* the game's own data files, built in: up to a NULL name; may be NULL */

    int rows, cols; /* of its terminal; 0 when it has none */
    const DcLook *look;
    Picture title_art;
    const Controls *controls;
    const Action *actions; /* the Act tab */
    int action_count;
    const char *const *slots; /* the Gear tab's places: "Weapon", "Armor"; up to a NULL */
    const char *slot_empty;   /* NULL for "none" */
    const Action *lookups;    /* more of the Info tab: keys that open one of the game's own pages */
    int lookup_count;
    const char *symbols; /* for "What's that?": the symbols the game can explain; NULL for none */
    const char *give_up; /* keys that end the game for good; NULL for none */
    const Option *options;
    int option_count;
    const ManualPage *manual;
    int manual_count;
    bool first_person; /* the top screen looks along map.heading */

    /* On the game's thread. */
    int (*run)(DcStart start); /* the whole game, from its start to its end */
    void (*look_at)(
        View *view); /* fills in a cleared view; the map still has what it had last time */
    /* Writes the whole game while it waits for a key. The file is in memory, so this takes
     * milliseconds, and the card gets it later. Afterward the game's variables are put back as they
     * were, so it may leave a mess. A game whose own code opens save_file by name gets the same
     * file. NULL when there are no saves. */
    bool (*save)(FILE *out);
    /* On the app's thread. */
    void (*start_line)(char *out,
                       size_t size); /* the options as the game takes them; may be NULL */
    const char *options_name;        /* the environment variable it reads them from; may be NULL */
    int (*item_actions)(const ListItem *item,
                        Action out[ITEM_ACTIONS]); /* what can be done, likeliest first */
    const char *(*gear_keys)(
        const View *view,
        const ListItem *item);          /* what choosing it in the Gear tab does, or
                                         * NULL to show its actions; the hook itself may be NULL */
    const char *(*explain)(int symbol); /* from the game's fixed tables only */
    /* Keys the app should type by itself now, unseen, because an option was changed in the game.
     * False when there is nothing to do. May be NULL. */
    bool (*catch_up)(char *keys, size_t size);
    void (*scores)(const char *printed, char *out,
                   size_t size);   /* tidies the score list; may be NULL */
    void (*win_art)(Picture *out); /* may be NULL */
} DcGame;

extern const DcGame dc_game;

/* The options as they are set now. For any thread. */
int option_number(const char *id);
const char *option_text(const char *id);

#endif
