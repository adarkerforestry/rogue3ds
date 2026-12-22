#include "dc_plan.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>

/* What a planned key answers. */
typedef enum { FIRST, WAY, ITEM, FOLLOWING, UNSEEN } Role;
typedef struct {
    Role role;
    int key;
    const char *remark; /* of a FIRST */
    int fight_hp;       /* the same; 0 when it is no fight */
} Planned;

#define PLAN_MAX 128
static Planned plan[PLAN_MAX];
static int planned, at;

static struct {
    const char *remark;
    int times, fight_hp;
} doing; /* the command that was sent last */

#define TYPED_MAX 32
static struct {
    int key[TYPED_MAX], count;
} typed, before; /* for games that can't repeat by themselves */

void plan_reset(void)
{
    plan_drop();
    memset(&doing, 0, sizeof doing);
    typed.count = before.count = 0;
    travel_stop();
}

void plan_drop(void) { planned = at = 0; }
bool plan_is_unseen(void) { return at < planned && plan[at].role == UNSEEN; }

static void add(Role role, int key, const char *remark, int fight_hp)
{
    if (planned < PLAN_MAX) {
        plan[planned++] = (Planned){ role, key, remark, fight_hp };
    }
}

static void repeat(void)
{
    const char *theirs = dc_game.controls->repeat;
    if (theirs != NULL) {
        add(FIRST, (uint8_t)theirs[0], doing.remark, doing.fight_hp);
        return;
    }
    for (int i = 0; i < typed.count; i++) {
        add(i == 0 ? FIRST : FOLLOWING, typed.key[i], doing.remark, doing.fight_hp);
    }
}

static void add_keys(const char *keys, const char *remark, int fight_hp, int way, int item)
{
    const int step = way < 0 ? 0 : dc_game.controls->way[way];
    Role next = FIRST;
#define ADD(role, key)                                                                             \
    (add(next == FIRST ? FIRST : (role), key, remark, fight_hp), next = FOLLOWING)
    for (const char *c = keys; *c; c++) {
        if (*c != '%') {
            ADD(FOLLOWING, (uint8_t)*c);
            continue;
        }
        switch (*++c) {
        case 'd':
            if (step) {
                ADD(WAY, step);
            }
            break;
        case 'D':
            if (step) {
                ADD(WAY, toupper(step));
            }
            break;
        case '^':
            if (step) {
                ADD(WAY, step & 31);
            }
            break;
        case 'c':
            if (item) {
                ADD(ITEM, item);
            }
            break;
        case ';': next = FIRST; break;
        case 'r': repeat(); break;
        case '\0': return;
        default: ADD(FOLLOWING, (uint8_t)*c);
        }
    }
#undef ADD
}

void plan_action(const Action *action, int way, int item)
{
    add_keys(action->keys, action->remark, 0, way, item);
}

void plan_fight(int way, const View *view)
{
    const Controls *c = dc_game.controls;
    const char *keys = c->smart != NULL ? c->smart(view, way) : c->fight;
    if (keys != NULL) {
        add_keys(keys, NULL, view->hp, way, 0);
    }
}

void plan_text(const char *text)
{
    for (; *text; text++) {
        add(FOLLOWING, (uint8_t)*text, NULL, 0);
    }
    add(FOLLOWING, '\n', NULL, 0);
}

void plan_unseen(const char *keys)
{
    for (; *keys; keys++) {
        add(UNSEEN, (uint8_t)*keys, NULL, 0);
    }
}

static bool answers(Role role, Ask ask)
{
    switch (role) {
    case FIRST: return ask == ASK_COMMAND;
    case WAY: return ask == ASK_DIRECTION;
    case ITEM: return ask == ASK_CHOICE;
    case FOLLOWING: return ask != ASK_COMMAND && ask != ASK_MORE && ask != ASK_PAGE;
    case UNSEEN: break;
    }
    return true;
}

int plan_next(const View *view)
{
    const char *refused = dc_game.controls->refused;
    if (refused != NULL && strstr(view->message, refused) != NULL) {
        plan_drop();
    }
    if (view->ask == ASK_COMMAND) { /* the last command ended without asking for the rest */
        while (at < planned && plan[at].role != FIRST && plan[at].role != UNSEEN) {
            at++;
        }
    }
    if (at >= planned) {
        plan_drop();
        return -1;
    }
    return answers(plan[at].role, view->ask) ? plan[at].key : -1;
}

void plan_sent(const View *view, int key)
{
    const Planned now = at < planned && plan[at].key == key && answers(plan[at].role, view->ask)
                            ? plan[at++]
                            : (Planned){ FOLLOWING, 0, NULL, 0 };
    if (now.role == UNSEEN) {
        return;
    }
    const bool taken_back =
        key == KEY_ESCAPE && (view->ask == ASK_DIRECTION || view->ask == ASK_CHOICE);
    if (view->ask == ASK_COMMAND && key != KEY_ESCAPE) {
        doing.times = now.remark != NULL && now.remark == doing.remark ? doing.times + 1 : 1;
        doing.remark = now.remark;
        doing.fight_hp = now.fight_hp;
        before = typed;
        typed.count = 0;
    }
    if (taken_back) {
        doing.fight_hp = 0;
        typed = before; /* as the games do: it never happened */
    } else if (view->ask != ASK_MORE && view->ask != ASK_PAGE && key != KEY_ESCAPE
               && typed.count < TYPED_MAX) {
        typed.key[typed.count++] = key;
    }
}

void plan_remark(const View *view, char *out, size_t size)
{
    if (doing.remark != NULL) {
        snprintf(out, size, doing.times > 1 ? "%s (%d turns)." : "%s.", doing.remark, doing.times);
    } else if (doing.fight_hp > view->hp) {
        snprintf(out, size, "Fight stopped. You lost %d HP.", doing.fight_hp - view->hp);
    } else if (doing.fight_hp > 0) {
        snprintf(out, size, "Fight stopped. You aren't hurt.");
    }
}

/* ---- walking there ---- */

static struct {
    const char *goal; /* its symbols; NULL when nobody walks */
    int x, y, hp;     /* x is negative before the first step */
} walk;

static bool is_goal(const MapCell *c, Kind kind)
{
    (void)kind;
    return c->ch != 0 && strchr(walk.goal, c->ch) != NULL;
}

static int way_there(const Map *m)
{
    return map_way(m, kind_of, is_goal, !dc_game.controls->four_ways);
}

static bool there(const Map *m)
{
    MapCell here = { .ch = (uint8_t)map_ch(m, m->hero_x, m->hero_y) };
    if (here.ch != 0 && m->cell[m->hero_y * m->width + m->hero_x].under != 0) {
        here.ch = m->cell[m->hero_y * m->width + m->hero_x].under;
    }
    return is_goal(&here, KIND_NONE);
}

bool monster_shown(const Map *m)
{
    for (int i = 0; i < m->width * m->height; i++) {
        if (cell_kind(&m->cell[i]) == KIND_MONSTER) {
            return true;
        }
    }
    return false;
}

bool travel_begin(const View *view, const char *keys)
{
    for (size_t i = 0; i < sizeof dc_game.controls->travel / sizeof *dc_game.controls->travel;
         i++) {
        const char *command = dc_game.controls->travel[i].keys;
        if (command == NULL || strcmp(command, keys) != 0) {
            continue;
        }
        walk.goal = dc_game.controls->travel[i].symbols;
        walk.x = walk.y = -1;
        walk.hp = view->hp;
        if (view->map.hero_x >= 0 && !there(&view->map) && way_there(&view->map) >= 0) {
            return true;
        }
    }
    travel_stop();
    return false;
}

void travel_stop(void) { walk.goal = NULL; }
bool traveling(void) { return walk.goal != NULL; }

int travel_way(const View *view)
{
    const Map *m = &view->map;
    /* Before the first step, the message still says something old. */
    const bool stuck =
        walk.x >= 0 && (view->message[0] != '\0' || (m->hero_x == walk.x && m->hero_y == walk.y));
    const int way = m->hero_x < 0 || stuck || view->hp < walk.hp || there(m) || monster_shown(m)
                        ? -1
                        : way_there(m);
    if (way < 0) {
        travel_stop();
    }
    walk.x = m->hero_x;
    walk.y = m->hero_y;
    return way;
}
