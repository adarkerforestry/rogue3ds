/*
 * Runs a game that was written as a program of its own as a function: it starts fresh every time
 * and comes back when it would have exited. compat/dc_rename.h sends the game's calls to the system
 * here.
 */
#ifndef DC_HOST_H
#define DC_HOST_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#define KEY_HANGUP (-1) /* the player is leaving now: save and stop */
#define KEY_SAVE (-2)   /* the same, but go on when saving fails */
#define KEY_ESCAPE 27

/* A file that is part of the program: reading it needs no card. */
typedef struct {
    const char *name;
    const void *data;
    size_t size;
} HostFile;

typedef struct {
    int (*next_key)(void);       /* waits for a key; it never returns the KEY_ codes below 0 */
    void (*show)(void);          /* the screen changed; may be NULL */
    void (*text)(const char *s); /* what the game prints outside its screen; may be NULL */
    void (*pause)(int ms);       /* may be NULL */
    void (*before_file)(void);   /* about to open a file; may be NULL */
    const char *name;            /* the player's */
    const char *options;         /* DcGame.start_line's, NULL for none */
    const char *options_name; /* the environment variable the game looks for them in; may be NULL */
    int32_t seed;             /* also the time the game sees, in seconds since 1970 */
    int fixes;
    const char *file_from, *file_to; /* a file that has another name in this run; may be NULL */
    /* The saved game stays in memory. The game finds it under this name, and nothing it does there
     * reaches the card: the app writes that file. May be NULL. */
    const char *save_name;
    const void *saved; /* what START_RESTORE reads; may be NULL */
    size_t saved_size;
    const HostFile *files; /* up to a NULL name; may be NULL */
} DcHost;

int host_run(const DcHost *host, int (*program)(void));
/* While the game waits for a key: has `write` put the game into memory. The game's variables are
 * the same afterward, whatever it did to them, even if it tried to exit. The result is malloc'd and
 * has room for `spare` more bytes. */
bool host_save(bool (*write)(FILE *out), size_t spare, void **data, size_t *size);

/* For games and their adapters, on the game's thread. */
int host_key(void);   /* waits for the next key */
void host_show(void); /* lets the player see a step in the middle of a move */
void host_pause(int ms);
void host_say(const char *s); /* onto the page that follows the game */
FILE *host_saved(void); /* the saved game, from its start; NULL when there is none. Close it */
void host_exit(int status) __attribute__((noreturn));
int32_t host_seed(void);
const char *host_name(void);

#endif
