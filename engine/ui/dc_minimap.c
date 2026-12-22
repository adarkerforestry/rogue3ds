/* The level on the bottom screen, in the symbols of the top one. 80 columns there leave 4 by 5
 * pixels for a square: what is a letter above has a tiny one here, and what is a picture above has
 * a solid mark. A small map gets the same two, three or more times as large. */
#include "dc_minimap.h"

#include <math.h>

#include "dc_cells.h"
#include "dc_grid.h"
#include "dc_limit.h"
#include "dc_scene.h"

#define MARK_W 4
#define MARK_H 5
#define MAP_Y (3 * GRID_H + 1)
#define MAP_H (7 * GRID_H - 2)
#define SCREEN_W (GRID_COLS * GRID_W)
#define MOST_ROWS (MAP_H / MARK_H)
#define MOST_COLUMNS 80

static uint32_t rgb(Color c) { return shade(c, 1.0f); }

/* A frame one pixel wide, inside the rectangle. */
static void frame(Rect r, uint32_t color)
{
    gfx_box((Rect){ r.x0, r.y0, r.x1, r.y0 + 1 }, color);
    gfx_box((Rect){ r.x0, r.y1 - 1, r.x1, r.y1 }, color);
    gfx_box((Rect){ r.x0, r.y0, r.x0 + 1, r.y1 }, color);
    gfx_box((Rect){ r.x1 - 1, r.y0, r.x1, r.y1 }, color);
}

static Rect around(Rect r, float by)
{
    return (Rect){ r.x0 - by, r.y0 - by, r.x1 + by, r.y1 + by };
}

/* ---- which part, and where on the screen ---- */

typedef struct {
    Part part;
    float left, top, w, h; /* w, h: of a square */
} Placing;

static Rect place(const Placing *p, int x, int y, int w, int h)
{
    const float left = p->left + (float)(x - p->part.x) * p->w,
                top = p->top + (float)(y - p->part.y) * p->h;
    return (Rect){ left, top, left + (float)w * p->w, top + (float)h * p->h };
}

static Rect everything(const Placing *p)
{
    return place(p, p->part.x, p->part.y, p->part.w, p->part.h);
}

bool minimap_fits(const Map *m) { return m->width <= MOST_COLUMNS && m->height <= MOST_ROWS; }

/* So much of a longer side, with the hero in its middle where that is possible. */
static void shorten(int *start, int *length, int most, int hero)
{
    if (*length <= most) {
        return;
    }
    *start = limit(hero - most / 2, *start, *start + *length - most);
    *length = most;
}

/* All of the map, or what the game's own screen shows, or what is around the hero. */
static Part part_shown(const Map *m, bool beside)
{
    Part p = { 0, 0, m->width, m->height };
    if (minimap_fits(m)) {
        return p;
    }
    if (m->panel_w > 0) {
        p = (Part){ m->panel_x, m->panel_y, m->panel_w, m->panel_h };
    }
    shorten(&p.x, &p.w, beside ? 66 : MOST_COLUMNS - 1, m->hero_x);
    shorten(&p.y, &p.h, MOST_ROWS, m->hero_y);
    return p;
}

/* As large as fits, in whole pixels. A part of a larger map is at the left, for what stands beside
 * it. */
static Placing place_marks(const Map *m, bool beside)
{
    Placing p = { part_shown(m, beside), 1, MAP_Y, MARK_W, MARK_H };
    if (!minimap_fits(m)) {
        return p;
    }
    int k = 1;
    while ((k + 1) * MARK_W * p.part.w <= SCREEN_W && (k + 1) * MARK_H * p.part.h <= MAP_H) {
        k++;
    }
    p.w = (float)(k * MARK_W);
    p.h = (float)(k * MARK_H);
    p.left = floorf((SCREEN_W - p.w * (float)p.part.w) / 2);
    p.top += floorf((MAP_H - p.h * (float)p.part.h) / 2);
    return p;
}

/* ---- marks ---- */

typedef struct {
    uint8_t x0, y0, x1, y1;
} Block; /* of a mark's 4 by 5 */
typedef struct {
    uint8_t alpha;
    Block block[2];
} Mark;

static void draw_block(Rect at, Block b, uint32_t color)
{
    const float x = (at.x1 - at.x0) / MARK_W, y = (at.y1 - at.y0) / MARK_H;
    if (b.x1 > b.x0) {
        gfx_box((Rect){ at.x0 + b.x0 * x, at.y0 + b.y0 * y, at.x0 + b.x1 * x, at.y0 + b.y1 * y },
                color);
    }
}

/* From the middle to every side where the wall goes on. */
static void draw_joined(const Glyph *g, Rect at, uint32_t color)
{
    const bool left = g->joins & JOIN_LEFT, right = g->joins & JOIN_RIGHT, corner = !left || !right;
    if (g->ch == '|') {
        draw_block(at, (Block){ 1, 0, 3, 5 }, color);
        return;
    }
    draw_block(at, (Block){ left ? 0 : 1, 1, right ? 4 : 3, 3 }, color);
    if (corner && (g->joins & JOIN_UP)) {
        draw_block(at, (Block){ 1, 0, 3, 1 }, color);
    }
    if (corner && (g->joins & JOIN_DOWN)) {
        draw_block(at, (Block){ 1, 3, 3, 5 }, color);
    }
}

static void draw_mark(const Glyph *g, Rect at, const PlayLook *p)
{
    static const Mark solid = { 255, { { 0, 0, 4, 5 } } },
                      shaded = { 255, { { 0, 0, 2, 3 }, { 2, 3, 4, 5 } } };
    static const Mark own[KIND_COUNT] = {
        [KIND_FLOOR] = { 150, { { 1, 2, 3, 4 } } },
        [KIND_PASSAGE] = { 150, { { 0, 0, 4, 5 } } },
        [KIND_RUBBLE] = { 190, { { 1, 1, 3, 4 } } },
        [KIND_DOOR_OPEN] = { 255, { { 1, 0, 3, 2 }, { 1, 3, 3, 5 } } },
    };
    const uint32_t color = rgb(cell_color(p->palette, g->kind, g->color));
    if (g->kind == KIND_HERO) {
        if (p->blink) { /* in reverse, like a cursor: a thin @ is hard to find */
            gfx_box(around(at, 1), color);
            gfx_tiny(at, g->ch, cell_look.background);
        }
        return;
    }
    const bool stands =
        kind_glows(g->kind) && !kind_is_structure(g->kind) && own[g->kind].alpha == 0;
    if ((stands || (symbols_are_typed(p->symbols) && g->kind != KIND_FLOOR))
        && gfx_tiny(at, g->ch, color)) {
        return;
    }
    if (g->kind == KIND_WALL && symbol_tile(g->ch) == TILE_JOINED) {
        draw_joined(g, at, color);
        return;
    }
    const bool dotted =
        (g->kind == KIND_PASSAGE || g->kind == KIND_VEIN) && symbols_are_pictures(p->symbols);
    const Mark *mark = dotted ? &shaded : own[g->kind].alpha != 0 ? &own[g->kind] : &solid;
    for (int i = 0; i < 2; i++) {
        draw_block(at, mark->block[i], fainter(color, mark->alpha));
    }
}

/* Where walls fill squares, only what stands out glows: the rest would blur at this size. */
static void draw_mark_light(const Glyph *g, Rect at, const PlayLook *p)
{
    const bool few = look_used()->dense_walls;
    const bool chosen = g->kind == KIND_HERO || g->kind == KIND_MONSTER || g->kind == KIND_STAIRS
                        || g->kind == KIND_DOOR || g->kind == KIND_GOLD;
    if (!(few ? chosen : kind_glows(g->kind)) || (g->kind == KIND_HERO && !p->blink)) {
        return;
    }
    const float size = (few ? 0.9f : 1.0f) * (at.x1 - at.x0),
                light = (few ? 0.55f : 0.6f) * cell_look.glow;
    glow_add(
        g, (Point){ (at.x0 + at.x1) / 2, (at.y0 + at.y1) / 2, 0.5f }, size, size,
        shade(light_of(p->palette, g->kind, cell_color(p->palette, g->kind, g->color)), light));
}

/* ---- walls between squares, which wireframe games have ---- */

static void draw_edge(Rect r, int side, int what, uint32_t color)
{
    switch (side) {
    case NORTH: r.y1 = r.y0 + 1; break;
    case SOUTH: r.y0 = r.y1 - 1; break;
    case WEST: r.x1 = r.x0 + 1; break;
    default: r.x0 = r.x1 - 1; break;
    }
    if (what == EDGE_ARCH) { /* open in the middle */
        Rect far = r;
        if (side == NORTH || side == SOUTH) {
            r.x1 = r.x0 + (far.x1 - far.x0) / 3;
            far.x0 = far.x1 - (r.x1 - r.x0);
        } else {
            r.y1 = r.y0 + (far.y1 - far.y0) / 3;
            far.y0 = far.y1 - (r.y1 - r.y0);
        }
        gfx_box(far, color);
    }
    gfx_box(r, color);
}

static void draw_edges(const Map *m, const Placing *at, int palette)
{
    const uint32_t door = rgb(kind_color(palette, KIND_DOOR));
    for (int y = at->part.y; y < at->part.y + at->part.h; y++) {
        for (int x = at->part.x; x < at->part.x + at->part.w; x++) {
            const int edges = m->cell[y * m->width + x].edges;
            for (int side = NORTH; edges != 0 && side <= WEST; side++) {
                const int what = edge_of(edges, side);
                if (what != EDGE_NONE) {
                    draw_edge(place(at, x, y, 1, 1), side, what,
                              what == EDGE_WALL ? cell_look.wall : door);
                }
            }
        }
    }
}

static void draw_marks(const Map *m, const PlayLook *p, bool beside)
{
    static Glyph glyphs[SCENE_MAX];
    const Placing at = place_marks(m, beside);
    if (!minimap_fits(m)) {
        frame(around(everything(&at), 1), fainter(cell_look.wall, 96));
    }
    const int count = scene_build(m, p->symbols, at.part, glyphs);
    for (int i = 0; i < count; i++) {
        draw_mark(&glyphs[i], place(&at, glyphs[i].x, glyphs[i].y, 1, 1), p);
    }
    draw_edges(m, &at, p->palette);
    for (int i = 0; i < count && cell_look.glow > 0.0f; i++) {
        draw_mark_light(&glyphs[i], place(&at, glyphs[i].x, glyphs[i].y, 1, 1), p);
    }
}

/* ---- a level too large for the marks: every square as a dot ---- */

static Kind dot_kind(const MapCell *c) { return c->ch == ' ' ? KIND_NONE : cell_kind(c); }

/* Squares of the same kind and color beside each other are one box. Monsters stay apart. */
static int same_dots(const MapCell *c, int most)
{
    int n = 1;
    while (n < most && dot_kind(c) != KIND_MONSTER && dot_kind(&c[n]) == dot_kind(c)
           && c[n].color == c->color) {
        n++;
    }
    return n;
}

static void draw_dots(const Map *m, const Placing *at, int palette)
{
    for (int y = 0; y < m->height; y++) {
        for (int x = 0, n; x < m->width; x += n) {
            const MapCell *c = &m->cell[y * m->width + x];
            const Kind kind = dot_kind(c);
            n = same_dots(c, m->width - x);
            if (kind == KIND_NONE || kind == KIND_HERO) {
                continue;
            }
            Rect r = place(at, x, y, n, 1);
            if (kind == KIND_MONSTER) {
                r.x1 += 0.5f;
                r.y1 += 0.5f;
            }
            gfx_box(r, fainter(rgb(cell_color(palette, kind, c->color)),
                               kind == KIND_FLOOR ? 120 : 255));
        }
    }
}

/* With a frame around the part that the marks would show. */
static void draw_whole(const Map *m, const PlayLook *p, bool beside)
{
    const Part part = part_shown(m, beside);
    const float fits = fminf((SCREEN_W - 2) / (float)m->width, (float)MAP_H / (float)m->height);
    const float s = fits > 4.0f ? 4.0f : fits >= 0.5f ? floorf(fits * 2) / 2 : fits;
    const Placing at = { { 0, 0, m->width, m->height },
                         floorf((SCREEN_W - s * (float)m->width) / 2),
                         floorf(MAP_Y + (MAP_H - s * (float)m->height) / 2),
                         s,
                         s };
    frame(around(everything(&at), 1), fainter(cell_look.wall, 120));
    draw_dots(m, &at, p->palette);
    frame(place(&at, part.x, part.y, part.w, part.h), fainter(cell_look.accent, 200));
    if (m->hero_x >= 0 && p->blink) {
        gfx_box(around(place(&at, m->hero_x, m->hero_y, 1, 1), 1.5f),
                rgb(kind_color(p->palette, KIND_HERO)));
    }
}

void minimap_draw(const Map *m, const PlayLook *p, bool beside)
{
    if (p->whole && !minimap_fits(m)) {
        draw_whole(m, p, beside);
    } else {
        draw_marks(m, p, beside);
    }
}
