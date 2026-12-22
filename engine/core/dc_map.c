#include "dc_map.h"

#include <string.h>

void map_clear(Map *m, int width, int height)
{
    width = width < 1 ? 1 : width > MAP_WIDTH_MAX ? MAP_WIDTH_MAX : width;
    height = height < 1 ? 1 : height > MAP_CELLS_MAX / width ? MAP_CELLS_MAX / width : height;
    memset(m, 0, offsetof(Map, cell) + (size_t)(width * height) * sizeof m->cell[0]);
    m->width = width;
    m->height = height;
    m->hero_x = m->hero_y = -1;
}

void map_copy(Map *to, const Map *from)
{
    memcpy(to, from,
           offsetof(Map, cell) + (size_t)(from->width * from->height) * sizeof from->cell[0]);
}

void map_put(Map *m, int x, int y, int ch, Kind kind)
{
    if (!map_has(m, x, y)) {
        return;
    }
    MapCell *c = map_at(m, x, y);
    if (kind == KIND_HERO || kind == KIND_MONSTER) {
        if (c->kind != KIND_HERO && c->kind != KIND_MONSTER && c->ch != ' ') {
            c->under = c->ch;
        }
    } else {
        c->under = 0;
    }
    if (kind == KIND_HERO) {
        m->hero_x = x;
        m->hero_y = y;
    }
    c->ch = (uint8_t)ch;
    c->kind = (uint8_t)kind;
}

static const int way_x[8] = { 0, 1, 1, 1, 0, -1, -1, -1 }, way_y[8] = { -1, -1, 0, 1, 1, 1, 0, -1 };

/* What the ground there is, whoever stands on it. */
static Kind ground(const Map *m, int x, int y, MapKindOf kind_of)
{
    if (!map_has(m, x, y)) {
        return KIND_NONE;
    }
    const MapCell *c = &m->cell[y * m->width + x];
    const Kind kind = c->kind != KIND_NONE ? (Kind)c->kind : kind_of(c->ch);
    if (kind != KIND_HERO && kind != KIND_MONSTER) {
        return kind;
    }
    return c->under != 0 ? kind_of(c->under) : KIND_FLOOR;
}

static bool open_ground(Kind k)
{
    return k != KIND_NONE && k != KIND_WALL && k != KIND_VEIN && k != KIND_RUBBLE;
}

static bool walkable(Kind k, bool over_things)
{
    return k == KIND_FLOOR || k == KIND_PASSAGE || k == KIND_DOOR || k == KIND_DOOR_OPEN
           || k == KIND_STAIRS
           || (over_things && (k == KIND_ITEM || k == KIND_GOLD || k == KIND_PLANT));
}

static bool edge_shut(const Map *m, int x, int y, int way)
{
    if (way % 2 != 0) {
        return false; /* slanted steps and walls between squares don't go together */
    }
    const int side = way / 2, nx = x + way_x[way], ny = y + way_y[way];
    return edge_of(m->cell[y * m->width + x].edges, side) == EDGE_WALL
           || edge_of(m->cell[ny * m->width + nx].edges, (side + 2) % 4) == EDGE_WALL;
}

static int search(const Map *m, MapKindOf kind_of, MapTest goal, bool slanted, bool over_things)
{
    static bool been[MAP_CELLS_MAX];
    static uint16_t wave[MAP_CELLS_MAX];
    int count = 0;
    memset(been, 0, (size_t)(m->width * m->height));
    for (int i = 0; i < m->width * m->height; i++) {
        MapCell c = m->cell[i];
        const Kind kind = ground(m, i % m->width, i / m->width, kind_of);
        if ((c.kind == KIND_HERO || c.kind == KIND_MONSTER) && c.under != 0) {
            c.ch = c.under;
        }
        if (goal(&c, kind)) {
            been[i] = true;
            wave[count++] = (uint16_t)i;
        }
    }
    /* From the goals outward, so that the first way to arrive here is the shortest. */
    for (int at = 0; at < count; at++) {
        const int fy = wave[at] / m->width, fx = wave[at] % m->width;
        static const int order[8] = { 2, 0, 4, 6, 3, 5, 1, 7 }; /* straight steps first */
        for (int i = 0; i < (slanted ? 8 : 4); i++) {
            const int way = order[i], tx = fx + way_x[way], ty = fy + way_y[way];
            if (!map_has(m, tx, ty) || been[ty * m->width + tx] || edge_shut(m, fx, fy, way)) {
                continue;
            }
            if (way % 2 != 0
                && (!open_ground(ground(m, tx, fy, kind_of))
                    || !open_ground(ground(m, fx, ty, kind_of)))) {
                continue;
            }
            if (ty == m->hero_y && tx == m->hero_x) {
                return (way + 4) % 8;
            }
            if (!walkable(ground(m, tx, ty, kind_of), over_things)) {
                continue;
            }
            been[ty * m->width + tx] = true;
            wave[count++] = (uint16_t)(ty * m->width + tx);
        }
    }
    return -1;
}

int map_way(const Map *m, MapKindOf kind_of, MapTest goal, bool slanted)
{
    if (m->hero_x < 0) {
        return -1;
    }
    const int way = search(m, kind_of, goal, slanted, false);
    return way >= 0 ? way : search(m, kind_of, goal, slanted, true);
}
