/* Turns the player's choice into the keys the game wants, one per question. No 3DS types. */
#ifndef DC_PLAN_H
#define DC_PLAN_H

#include "dc_game.h"
#include "dc_host.h"

void plan_reset(void);
/* A command and the answers it needs; way is 0 to 7 and item a key of the pack, or -1 and 0 for the
 * player to decide when the game asks. */
void plan_action(const Action *action, int way, int item);
void plan_fight(int way,
                const View *view);  /* the hero's health is looked at again when it is over */
void plan_text(const char *text);   /* typed into a line the game is reading, with a return */
void plan_unseen(const char *keys); /* the app's own business: DcGame.catch_up */
bool plan_is_unseen(void);
void plan_drop(void);

/* The next key when the game asks what the plan answers, or -1. */
int plan_next(const View *view);
void plan_sent(const View *view, int key); /* every key that goes to the game, planned or not */

/* What the last command did, for when the game says nothing about it; out is left alone if there is
 * nothing. */
void plan_remark(const View *view, char *out, size_t size);

/* The walk to the stairs and the like. Whether these keys are a command that walks first, and there
 * is a way. */
bool travel_begin(const View *view, const char *keys);
void travel_stop(void);
bool traveling(void);
int travel_way(const View *view); /* the next step, or -1 when it is over */
bool monster_shown(const Map *m);

#endif
