/* What the buttons mean, for one frame at a time. */
#ifndef DC_PAD_H
#define DC_PAD_H

#include <stdbool.h>
#include <stdint.h>

#include "dc_view.h"

enum { /* bits for held and pressed */
       PAD_UP = 1,
       PAD_DOWN = 2,
       PAD_LEFT = 4,
       PAD_RIGHT = 8,
       PAD_A = 16,
       PAD_B = 32,
       PAD_X = 64,
       PAD_Y = 128,
       PAD_L = 256,
       PAD_START = 512,
       PAD_R = 1024,
};
#define PAD_DIRECTIONS 15

typedef enum {
    DO_NOTHING,
    DO_GO_ON,
    DO_YES,
    DO_NO,
    DO_LEFT,
    DO_RIGHT,
    DO_CANCEL, /* answers */
    DO_WAY,    /* a direction that was asked for */
    DO_MOVE,
    DO_RUN,
    DO_FIGHT, /* with a direction */
    DO_HERE,  /* A: what this square is for, or a rest */
    DO_REST,
    DO_SEARCH,
} Do;
typedef struct {
    Do what;
    int way;
} PadAct; /* way: 0 to 7, clockwise from north */

typedef struct {
    uint32_t pressed, held;
    Ask ask;
    int hp;
    bool on_goal;   /* A does something here: it isn't a rest, and holding it isn't one either */
    bool calm;      /* nothing dangerous in sight and no news: what is held may go on */
    bool hurt;      /* resting would help */
    bool four_ways; /* there are no slanted steps to wait for */
} PadInput;

typedef struct {
    uint32_t direction; /* held now, as PAD_ bits */
    int wait_ms;        /* until the direction counts */
    bool moved;         /* it already has: what follows is repeating */
    bool b_used;        /* B went with a direction, so letting go isn't "cancel" */
    bool b_down;
    int quiet_ms; /* A does nothing for a moment after a message */
    int last_hp;
    Ask last_ask;
    uint32_t holding; /* A or X, held to go on resting or searching */
    int hold_ms;      /* until the next time */
} PadState;

/* Call every frame, with waiting false while the game is busy: nothing pressed then is saved up. */
PadAct pad_step(PadState *p, const PadInput *in, bool waiting, int ms);
/* A new direction is pressed and only waits for a second one: a move is on its way. */
bool pad_move_is_due(const PadState *p);

/* Whichever way it is pushed first, up and down or left and right, is the only one that counts
 * until every direction is let go. x and y are the Circle Pad's, to tell which way a slanted push
 * leans. Returns held without the other directions. axis starts at 0. */
uint32_t pad_one_axis(uint32_t *axis, uint32_t held, int x, int y);

/* How far a value moves in this frame with the Circle Pad at x: slowly when tilted, fast when
 * pushed all the way. rest keeps what is less than one between frames. */
int pad_drift(float *rest, int x, int ms);

/* Direction bits to 0 to 7, or -1. */
int pad_way(uint32_t bits);

#endif
