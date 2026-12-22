/* The pack, straight from Rogue's own list, and what can be done with what is in it. */
#include <ctype.h>
#include <string.h>

#include "rogue_port.h"
#include "rogue_h.h"

/* In the order of DcGame.slots, from 1. */
enum { NO_SLOT, IN_HAND, WORN, ON_LEFT, ON_RIGHT };
const char *const rogue_slots[] = { "Weapon", "Armor", "Left", "Right", NULL };

static int slot_of(const THING *o)
{
    return o == cur_weapon        ? IN_HAND
           : o == cur_armor       ? WORN
           : o == cur_ring[LEFT]  ? ON_LEFT
           : o == cur_ring[RIGHT] ? ON_RIGHT
                                  : NO_SLOT;
}

static void cut_from(char *text, const char *part)
{
    char *at = strstr(text, part);
    if (at != NULL) {
        *at = '\0';
    }
}

/* Rogue's name for it, with fewer words about where it is worn: "A +1,+1 mace (in hand)". */
static void add_item(List *out, const THING *o)
{
    static const char *const notes[] = { "", " (in hand)", " (worn)", " (left hand)",
                                         " (right hand)" };
    char kept[sizeof prbuf], name[MAXSTR];
    memcpy(kept, prbuf, sizeof kept); /* Rogue may be in the middle of a sentence */
    snprintf(name, sizeof name, "%s", inv_name((THING *)(uintptr_t)o, false));
    memcpy(prbuf, kept, sizeof kept);
    const int slot = slot_of(o);
    cut_from(name, " (being worn)");
    cut_from(name, " (weapon in hand)");
    cut_from(name, " (on ");
    ListItem *item = list_add(out, o->o_packch, "%.70s%s", name, notes[slot]);
    if (item == NULL) {
        return;
    }
    item->slot = slot;
    item->type = o->o_type;
    item->wears = o->o_type == ARMOR                              ? WORN
                  : o->o_type == RING                             ? ON_LEFT
                  : o->o_type == WEAPON && !(o->o_flags & ISMANY) ? IN_HAND
                                                                  : 0;
}

void rogue_pack(List *out)
{
    for (const THING *o = CARRIED; o != NULL; o = next(o)) {
        add_item(out, o);
    }
}

/* The kind of thing each question is about; the type is what Rogue would look for in the pack. */
static int type_wanted(const char *question)
{
    static const struct {
        const char *verb;
        int type;
    } verbs[] = {
        { "quaff", POTION },   { "read", SCROLL },  { "eat", FOOD },
        { "wield", WEAPON },   { "wear", ARMOR },   { "put on", RING },
        { "zap with", STICK }, { "throw", WEAPON }, { "call", CALLABLE },
    };
    for (size_t i = 0; i < sizeof verbs / sizeof *verbs; i++) {
        if (strstr(question, verbs[i].verb) != NULL) {
            return verbs[i].type;
        }
    }
    return 0;
}

void rogue_choices(const char *question, List *out)
{
    const int type = type_wanted(question);
    for (const THING *o = CARRIED; o != NULL; o = next(o)) {
        if (type == 0 || o->o_type == type
            || (type == CALLABLE && o->o_type != FOOD && o->o_type != AMULET)) {
            add_item(out, o);
        }
    }
}

/* What it is for comes first. */
static Action main_action(const ListItem *item)
{
    switch (item->type) {
    case FOOD: return (Action){ .label = "Eat", .keys = "e%c" };
    case POTION: return (Action){ .label = "Quaff", .keys = "q%c" };
    case SCROLL: return (Action){ .label = "Read", .keys = "r%c" };
    case STICK: return (Action){ .label = "Zap", .keys = "z%c" };
    case ARMOR:
        return item->slot ? (Action){ .label = "Take off", .keys = "T" }
                          : (Action){ .label = "Wear", .keys = "W%c" };
    case RING:
        /* Which hand is only asked when there is a ring on each. */
        return item->slot
                   ? (Action){ .label = "Remove", .keys = item->slot == ON_LEFT ? "Rl" : "Rr" }
                   : (Action){ .label = "Put on", .keys = "P%c" };
    case WEAPON:
        return item->slot ? (Action){ .label = NULL } : (Action){ .label = "Wield", .keys = "w%c" };
    default: return (Action){ .label = NULL };
    }
}

int rogue_item_actions(const ListItem *item, Action out[ITEM_ACTIONS])
{
    static const Action drop = { .label = "Drop", .keys = "d%c" },
                        fling = { .label = "Throw", .keys = "t%c" };
    const bool weapon = item->type == WEAPON;
    /* Not first for what is in hand: two presses of A shouldn't disarm you across the room. */
    const bool drop_first = weapon && item->slot == IN_HAND;
    /* Rogue names kinds, so one that is known can't have another name; gear is named piece by
     * piece. */
    const bool known = strstr(item->text, " of ") != NULL && !weapon && item->type != ARMOR;
    int n = 0;
    out[n] = main_action(item);
    n += out[n].label != NULL;
    out[n++] = drop_first ? drop : fling;
    out[n++] = drop_first ? fling : drop;
    if (item->type != FOOD && item->type != AMULET && !known) {
        out[n++] = (Action){ .label = "Name", .keys = "c%c" };
    }
    if (item->slot == NO_SLOT && !weapon
        && item->type != ARMOR) { /* Rogue lets you hit things with anything */
        out[n++] = (Action){ .label = "Wield", .keys = "w%c" };
    }
    return n;
}

const char *rogue_gear_keys(const View *view, const ListItem *item)
{
    if (item->slot == IN_HAND) { /* Rogue can't put a weapon away, only change it */
        return NULL;
    }
    if (item->type == ARMOR && item->slot == NO_SLOT) {
        for (int i = 0; i < view->pack.count; i++) {
            if (view->pack.item[i].slot == WORN) {
                return "T%;W%c";
            }
        }
    }
    return main_action(item).keys;
}
