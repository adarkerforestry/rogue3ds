/*
 * What a game tells the app at every key it waits for. Only what the player already knows or may
 * look up for free goes in here, and filling it in must not change the game.
 */
#ifndef DC_VIEW_H
#define DC_VIEW_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "dc_map.h"

typedef enum {
    ASK_COMMAND, /* the next move */
    ASK_MORE,    /* a message to be read; `answer` goes on */
    ASK_PAGE,    /* `page` to be read; `answer` goes on */
    ASK_DIRECTION,
    ASK_YES_NO,
    ASK_CHOICE, /* one of `list`: an item, a spell, a race, a shop's shelf, a menu */
    ASK_TEXT,   /* a typed line */
    ASK_NUMBER, /* a typed number, from `low` to `high` */
    ASK_SYMBOL, /* any one character */
    ASK_KEY,    /* one or two answers in `list`: left and right give them, B sends Escape */
} Ask;

typedef enum {
    SHOWS_MAP,
    SHOWS_PAGE,  /* the map isn't on the game's screen; the top keeps the last one */
    SHOWS_GRAVE, /* view.grave has the words */
    SHOWS_WIN,
} Shows;

typedef struct {
    int key;   /* what choosing it sends */
    int slot;  /* 0 in the pack, otherwise 1 + the place it is worn or held in (DcGame.slots) */
    int wears; /* 1 + the place it could go to, or 0; places with the same name count as one */
    int type;  /* the game's own, for item_actions and the marker; any number */
    char text[84];
} ListItem;
#define LIST_MAX 64

typedef struct {
    int count;
    ListItem item[LIST_MAX];
} List;

typedef struct {
    char label[8];
    int value, most; /* most 0: no bar */
    Kind good;       /* its color; KIND_NONE means the health colors */
} Bar;

#define SIDE_MAX 7
#define BADGE_MAX 6
#define PAGE_MAX 6000
#define GRAVE_LINES 6

typedef struct {
    bool asking; /* set by the app: false for a step in the middle of a move, when the lists aren't
                  * needed and only the map and the bars have to be right */
    Ask ask;
    Shows shows;
    int answer; /* for ASK_MORE and ASK_PAGE: the key that goes on; 0 is a space */
    char message[240];
    bool is_question; /* the message asks: it isn't kept in the journal */
    bool calm;        /* nothing dangerous in sight and no news: what is held may go on */

    char place[20];            /* "Level 3", "Town" */
    char badge[BADGE_MAX][12]; /* "Hungry"; the most urgent first */
    Bar bar[2];                /* the first is health */
    char right[2][20];         /* at the end of the two status rows; the first is gold */
    char left[28];             /* the start of the second row when there is no second bar */
    char side[SIDE_MAX][8];    /* beside a narrow map: "ST  16" */
    int hp, hp_most;           /* for resting and for the danger pauses */

    int here; /* the key that A sends on this square (stairs down, say), or 0 to rest */

    List pack;            /* everything carried and worn */
    char question[60];    /* the title over `list`, or over the number */
    char detail[80];      /* a line below it: "Gold 120", what a class is good at */
    List list;            /* what ASK_CHOICE and ASK_KEY offer */
    int list_at;          /* the one the marker starts on */
    int low, high, start; /* ASK_NUMBER */
    int typed; /* ASK_TEXT, ASK_NUMBER: letters already on the game's line, to be erased first */

    char page_title[40];
    char page[PAGE_MAX]; /* lines end with \n; long ones are wrapped */

    struct {
        char name[32], lines[GRAVE_LINES][32];
    } grave;       /* $ and ! begin gold and red lines */
    unsigned turn; /* rises when something happened, so that a repeated message counts again */
    Map map;       /* last: copies stop after the cells in use */
} View;

void view_copy(View *to, const View *from);

ListItem *list_add(List *l, int key, const char *format, ...) __attribute__((format(printf, 3, 4)));

#endif
