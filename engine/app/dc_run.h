/* The game on its own thread. The rest of the app sees views and gives keys. */
#ifndef DC_RUN_H
#define DC_RUN_H

#include <stdbool.h>
#include <stdint.h>

#include "dc_game.h"
#include "dc_host.h"

typedef struct {
    int32_t seed;
    int fixes;
    char name[24];
    char options[256];
} NewGame;

/* Starts a game, continues the saved one, or lists the scores. */
void run_start(DcStart start, const NewGame *g);

typedef struct {
    bool waiting; /* the game wants a key, and the view is what it asks about */
    bool running;
    bool save_failed; /* there was no memory for it, or the game refused; it goes on */
    unsigned version; /* of the view */
} RunState;
RunState run_state(void);
void run_look(View *out); /* a copy of the newest view */
bool run_idle(void);      /* it waits, or has ended */

void run_send(int key);    /* only while waiting; KEY_SAVE keeps playing on failure */
void run_hang_up(void);    /* at any moment: takes effect when the game next wants a key */
void run_snapshot(void);   /* saves without stopping, now if the game waits and otherwise soon */
bool run_wait_end(int ms); /* true once it has ended */
float run_save_ms(void);   /* how long the last save kept the game */

/* What the game printed outside its screen, such as the score list. Read it after the end. */
const char *run_text(void);

/* For the app's other files on the card. */
const char *run_path(const char *name); /* in the game's folder. The last four stay valid */

#endif
