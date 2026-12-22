#ifndef ROGUE_PORT_H
#define ROGUE_PORT_H

#include "dc_game.h"

#define ROGUE_MANUAL_PAGES 10
extern const ManualPage rogue_manual[];

/* ---- items.c ---- */
extern const char *const rogue_slots[];
void rogue_pack(List *out);
void rogue_choices(const char *question, List *out); /* what Rogue would list for it */
int rogue_item_actions(const ListItem *item, Action out[ITEM_ACTIONS]);
const char *rogue_gear_keys(const View *view, const ListItem *item);

#endif
