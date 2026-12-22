/* From buttons to what the player means by them. */
#include "dc_pad.h"

#include <stdlib.h>

#include "dc_limit.h"

#define DIAGONAL_WAIT_MS 50 /* thumbs land on two directions a few frames apart */
#define FIRST_REPEAT_MS 260
#define REPEAT_MS 110
#define AFTER_MESSAGE_MS 400
#define AFTER_MESSAGE_DANGER_MS 900 /* a monster is in sight, so a rest gives it a free hit */
#define FIRST_HOLD_MS 450

int pad_way(uint32_t bits)
{
    switch (bits & PAD_DIRECTIONS) {
    case PAD_UP: return 0;
    case PAD_UP | PAD_RIGHT: return 1;
    case PAD_RIGHT: return 2;
    case PAD_DOWN | PAD_RIGHT: return 3;
    case PAD_DOWN: return 4;
    case PAD_DOWN | PAD_LEFT: return 5;
    case PAD_LEFT: return 6;
    case PAD_UP | PAD_LEFT: return 7;
    default: return -1;
    }
}

uint32_t pad_one_axis(uint32_t *axis, uint32_t held, int x, int y)
{
    const uint32_t upright = PAD_UP | PAD_DOWN, level = PAD_LEFT | PAD_RIGHT,
                   bits = held & PAD_DIRECTIONS;
    if (bits == 0) {
        *axis = 0;
    } else if (*axis == 0) {
        *axis = (bits & upright) == 0 || ((bits & level) != 0 && abs(x) > abs(y)) ? level : upright;
    }
    return held & (~(uint32_t)PAD_DIRECTIONS | *axis);
}

int pad_drift(float *rest, int x, int ms)
{
    enum {
        TILTED = 40,
        PUSHED = 150,
        SLOW = 4,
        FAST = 50
    }; /* the pad's own units, and steps a second */
    const float push = (float)limit(abs(x) - TILTED, 0, PUSHED - TILTED) / (PUSHED - TILTED);
    const float by = (SLOW + (FAST - SLOW) * push * push) * (float)ms / 1000.0f;
    *rest += x < 0 ? -by : by;
    const int whole = (int)*rest;
    *rest -= (float)whole;
    return whole;
}

static bool diagonal(uint32_t bits)
{
    return (bits & (PAD_UP | PAD_DOWN)) != 0 && (bits & (PAD_LEFT | PAD_RIGHT)) != 0;
}

/* A new direction, or another one: how long until it counts. Letting go of a diagonal passes
 * through one of its sides, and that isn't a new move. */
static void turn_to(PadState *p, uint32_t ways, bool four_ways)
{
    const bool relaxing = p->moved && diagonal(p->direction) && (ways & p->direction) == ways;
    const bool at_once = four_ways || (diagonal(ways) && !p->moved);
    p->wait_ms = relaxing ? FIRST_REPEAT_MS : at_once ? 0 : DIAGONAL_WAIT_MS;
    p->moved &= relaxing;
    p->direction = ways;
}

/* The direction to act on this frame, or -1. */
static int take_direction(PadState *p, const PadInput *in, bool waiting, int ms)
{
    const uint32_t ways = in->held & PAD_DIRECTIONS;
    if (pad_way(ways) < 0) {
        /* A tap can be shorter than the wait for a second direction. */
        const bool tapped =
            waiting && !p->moved && p->wait_ms > 0 && p->wait_ms <= DIAGONAL_WAIT_MS;
        const int way = tapped ? pad_way(p->direction) : -1;
        p->direction = 0;
        p->moved = false;
        return way;
    }
    if (ways != p->direction) {
        turn_to(p, ways, in->four_ways);
    } else {
        p->wait_ms -= ms;
    }
    return p->wait_ms > 0 || !waiting ? -1 : pad_way(ways);
}

#define NEVER (1 << 30)

static PadAct act(Do what) { return (PadAct){ what, 0 }; }

/* One of these buttons, or nothing. */
static PadAct answer(const PadInput *in, Do a, Do b)
{
    return act(in->pressed & PAD_A ? a : in->pressed & PAD_B ? b : DO_NOTHING);
}

static PadAct answer_question(PadState *p, const PadInput *in, int way)
{
    switch (in->ask) {
    case ASK_MORE: /* any new press. A direction then also does what it is for: blow after blow */
        return act(in->pressed != 0 ? DO_GO_ON : DO_NOTHING);
    case ASK_PAGE: return answer(in, DO_GO_ON, DO_GO_ON);
    case ASK_YES_NO: return answer(in, DO_YES, DO_NO);
    case ASK_KEY:
        if (in->pressed & (PAD_LEFT | PAD_RIGHT)) {
            return act(in->pressed & PAD_LEFT ? DO_LEFT : DO_RIGHT);
        }
        break;
    case ASK_DIRECTION:
        if ((in->pressed & PAD_B) || way < 0 || p->moved) {
            break;
        }
        p->moved = true;
        p->wait_ms = NEVER;
        return (PadAct){ DO_WAY, way };
    default: break;
    }
    return act(in->pressed & PAD_B ? DO_CANCEL : DO_NOTHING);
}

/* A step, a run with B or a fight with L. Only steps repeat. */
static PadAct go(PadState *p, const PadInput *in, int way)
{
    const bool fight = in->held & PAD_L, step = !fight && !p->b_down;
    p->wait_ms = !step ? NEVER : p->moved ? REPEAT_MS : FIRST_REPEAT_MS;
    p->moved = true;
    p->b_used |= p->b_down;
    return (PadAct){ step ? DO_MOVE : fight ? DO_FIGHT : DO_RUN, way };
}

static PadAct hold(PadState *p, uint32_t button, Do what)
{
    p->holding = button;
    p->hold_ms = FIRST_HOLD_MS;
    return act(what);
}

/* A goes on resting and X searching while they are held, until something happens. */
static PadAct go_on_holding(PadState *p, const PadInput *in, bool wounded, int ms)
{
    const bool rested = p->holding == PAD_A && !in->hurt;
    if ((in->held & p->holding) == 0 || wounded || !in->calm || rested) {
        p->holding = 0;
        return act(DO_NOTHING);
    }
    p->hold_ms -= ms;
    if (p->hold_ms > 0) {
        return act(DO_NOTHING);
    }
    p->hold_ms = REPEAT_MS;
    return act(p->holding == PAD_A ? DO_REST : DO_SEARCH);
}

bool pad_move_is_due(const PadState *p)
{
    return p->direction != 0 && !p->moved && p->wait_ms <= DIAGONAL_WAIT_MS;
}

PadAct pad_step(PadState *p, const PadInput *in, bool waiting, int ms)
{
    const bool new_question = in->ask != p->last_ask, wounded = in->hp < p->last_hp;
    const bool b_released = p->b_down && (in->held & PAD_B) == 0;

    p->b_used &= (in->pressed & PAD_B) == 0;
    p->b_down = (p->b_down || (in->pressed & PAD_B)) && !b_released;
    p->quiet_ms -= p->quiet_ms > 0 ? ms : 0;
    int way = take_direction(p, in, waiting, ms);
    if (!waiting) {
        return act(DO_NOTHING);
    }

    if (new_question && p->last_ask == ASK_MORE) {
        p->quiet_ms = in->calm ? AFTER_MESSAGE_MS : AFTER_MESSAGE_DANGER_MS;
    }
    p->last_ask = in->ask;
    p->last_hp = in->hp;
    /* A held direction stops at a question or a wound, and starts again when pressed again. */
    if ((new_question || wounded) && p->moved) {
        p->wait_ms = NEVER;
    }
    if (p->wait_ms > NEVER / 2) {
        way = -1;
    }

    if (in->ask != ASK_COMMAND) {
        return answer_question(p, in, way);
    }
    if (way >= 0) {
        return go(p, in, way);
    }
    if (b_released && !p->b_used) {
        return act(DO_CANCEL);
    }
    if ((in->pressed & PAD_A) && p->quiet_ms <= 0) {
        return hold(p, in->on_goal ? 0 : PAD_A, DO_HERE);
    }
    if (in->pressed & PAD_X) {
        return hold(p, PAD_X, DO_SEARCH);
    }
    return go_on_holding(p, in, wounded, ms);
}
