/*
 * The saved game. It lives in memory: saving and continuing never wait for the card, which gets its
 * copy in the background. The copy on the card stays there while the game goes on, until a newer
 * one replaces it or the game ends, so a dead battery loses what was played since then, not the
 * whole game.
 */
#ifndef DC_VAULT_H
#define DC_VAULT_H

#include <stdbool.h>
#include <stddef.h>

typedef enum { VAULT_EMPTY, VAULT_WHOLE, VAULT_DAMAGED } VaultState;

void vault_load(void); /* from the card. Not for the thread that draws */
VaultState vault_state(void);
int vault_fixes(void);
const void *
vault_data(size_t *size); /* without the trailer. Stays valid until the next put or drop */

/* On any thread. Seals and keeps the data, which was made with DC_SAVE_TRAILER bytes to spare, and
 * takes it over. */
bool vault_put(void *data, size_t size, int fixes);
void vault_drop(void); /* the game is over, or given up for another */
/* Puts a damaged one aside on the card. The name it got, or "" when that failed. Not for the
 * drawing thread. */
const char *vault_set_aside(void);

bool vault_writing(void);      /* the card doesn't have the newest one yet */
bool vault_take_failure(void); /* the card refused it; true once */
bool vault_retry(void);        /* writes the one in memory again */

#endif
