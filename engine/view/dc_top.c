/* The top screen: the dungeon from above, and the gravestone. */
#include <math.h>
#include <string.h>

#include "dc_atlas.h"
#include "dc_gfx.h"
#include "dc_scene.h"

/* A square is 1 wide and 1.25 high. The field of view is fixed so that the picture is as high as
 * the camera is far away: the distance is simply how much of the map to show, and 1.667 times
 * that is its width. */
#define SQUARE_H 1.25f
#define LETTER_W 0.75f /* 12 pixels at the middle zoom: one and a half times the font's own 8 */
#define LETTER_H (LETTER_W * 2.0f) /* the font's letters are twice as high as wide */
#define LETTER_DROP 0.047f         /* capitals sit a little above the middle of the font's box */
#define GLIDE 0.16f                /* part of the way to the player covered each frame */

static const float zoom_distance[ZOOM_COUNT] = { 12.0f, 15.0f,
                                                 19.8f }; /* 20, 25, 33 squares wide */
/* The walls' height at full depth, as a part of the camera's distance: their tops are then 1.13
 * times as large as the floor, whatever the zoom. It was 0.18 and 1.22 times, which was too much on
 * a console. */
#define HIGHEST 0.1125f
#define LAYERS 3  /* copies below the top one */
#define EYES 2.0f /* between them, at full slider */

static float camera_x = 40.0f, camera_y = 15.0f, camera_distance = 19.8f;

/* ---- symbols ---- */

typedef void (*Draw)(Rect place, float z, Rect uv,
                     uint32_t color); /* gfx_quad for paint, gfx_light for light */

typedef struct {
    float x, y, z, w, h;
} Place; /* x, y: the middle */

static void letter(int ch, const Place *p, uint32_t color, Draw draw)
{
    Rect uv, unused;
    if (!gfx_letter_uv(ch, &uv, &unused)) {
        return;
    }
    /* Half a texture pixel in on every side, in the picture too: the filter would mix in the
     * neighbors. */
    const float drop = LETTER_DROP * p->h / LETTER_H, half = p->w / 32;
    draw((Rect){ p->x - p->w / 2 + half, p->y + p->h / 2 - drop - half, p->x + p->w / 2 - half,
                 p->y - p->h / 2 - drop + half },
         p->z, uv, color);
}

/* A symbol in its place, seen from the middle of the screen, and how high it reaches. */
typedef struct {
    Glyph g;
    Color color;
    float x, y, bottom, top, w;
} Piece;
static Piece pieces[SCENE_MAX];
static int piece_count;

static void add_piece(Piece p)
{
    if (piece_count < SCENE_MAX) {
        pieces[piece_count++] = p;
    }
}

static void draw_symbol(const Piece *p, float z, uint32_t color, bool top, Draw draw)
{
    const int tile = p->g.text ? TILE_NONE : p->g.tile;
    if (tile == TILE_NONE) {
        letter(p->g.ch, &(Place){ p->x, p->y, z, p->w, p->w * 2 }, color, draw);
        return;
    }
    const float u = (float)(tile * ATLAS_TILE_STEP), v = ATLAS_TILE_Y;
    draw((Rect){ p->x - 0.5f, p->y + SQUARE_H / 2, p->x + 0.5f, p->y - SQUARE_H / 2 }, z,
         (Rect){ u + 0.5f, v + 0.5f, u + ATLAS_TILE_W - 0.5f, v + ATLAS_TILE_H - 0.5f }, color);
    if (top && tile == TILE_SHOP) { /* its number, inside the doorway */
        letter(p->g.ch, &(Place){ p->x, p->y - 0.04f, z, 0.44f, 0.68f }, color, draw);
    }
}

/* Light adds up over walls that fill their squares: a solid block of them would wash out. By how
 * many of the neighbors are rock too. */
typedef enum { DAMP_FLOOR, DAMP_SLICE, DAMP_TOP } Damp;
static float damped(const Glyph *g, Damp what)
{
    static const float walls[3][5] = {
        [DAMP_FLOOR] = { 0.85f, 0.72f, 0.50f, 0.25f, 0.0f },
        [DAMP_SLICE] = { 0.90f, 0.78f, 0.60f, 0.35f, 0.18f },
        [DAMP_TOP] = { 0.90f, 0.75f, 0.55f, 0.28f, 0.0f },
    };
    static const float vein_top[5] = { 0.95f, 0.85f, 0.68f, 0.48f, 0.35f };
    if (!look_used()->dense_walls || g->text || (g->kind != KIND_WALL && g->kind != KIND_VEIN)) {
        return 1.0f;
    }
    return what == DAMP_TOP && g->kind == KIND_VEIN ? vein_top[g->around] : walls[what][g->around];
}

/* How the picture being drawn is lit. */
typedef struct {
    int palette;
    float glow, high; /* high: of the walls, in the world's units */
    float flat;       /* 1 without depth, 0 with all that the setting can give */
} Light;

/* With depth, the copies below the top one shine past its edges. Flat, they are hidden behind it,
 * and the light on the ground makes up for them: measured, so that moving the
 * 3D slider leaves the glow as it was. */
#define FLAT_MORE 0.08f

/* On the ground, wide and weak, or around what stands, at its top. */
static void draw_light(const Light *l, Damp where)
{
    const bool ground = where == DAMP_FLOOR;
    const float size = ground ? 1.7f : 1.0f,
                strength = (ground ? 0.35f + FLAT_MORE * l->flat : 1.0f) * l->glow;
    for (int i = 0; i < piece_count; i++) {
        const Piece *p = &pieces[i];
        const float damp = damped(&p->g, where);
        if (kind_glows(p->g.kind) && damp > 0.0f) {
            glow_add(&p->g, (Point){ p->x, p->y, ground ? 0.0f : p->top * l->high }, size, -size,
                     shade(light_of(l->palette, p->g.kind, p->color), strength * damp));
        }
    }
}

static uint32_t top_color(const Piece *p, int palette, float glow)
{
    if (p->g.lit) {
        return palette == PALETTE_RED ? shade(kind_color(palette, KIND_HERO), 1.0f) : 0xffffffffu;
    }
    const bool inside_rock =
        glow > 0.0f && p->g.kind == KIND_WALL && damped(&p->g, DAMP_TOP) <= 0.0f;
    return inside_rock ? shade(p->color, 0.58f) : shade(hot(p->color, glow, p->g.kind), 1.0f);
}

/* Walls are bright all the way, as in Howard's picture. What stands in a room is darker below its
 * top, or the letter itself would be hard to read. With glow on, the lower copies are light like
 * the rest and add to the light around them. Painted, they were darker than their own glow. */
static uint32_t slice_color(const Piece *p, float glow, float part)
{
    const Glyph *g = &p->g;
    const bool wall = kind_is_structure(g->kind);
    if (glow <= 0.0f) {
        return shade(p->color, wall ? 0.4f + 0.4f * part : 0.28f + 0.27f * part);
    }
    /* Light adds up where copies overlap, which is most of a letter: more would fill it in. */
    const float light = wall ? 0.28f + 0.3f * part : 0.14f + 0.14f * part;
    return shade(
        p->color,
        light * (damped(g, DAMP_SLICE) * (g->tile >= TILE_GRANITE && !g->text ? 0.68f : 1.0f)));
}

static void draw_layer(const Light *l, int layer, bool structure)
{
    const float part = (float)layer / LAYERS;
    const bool top = layer == LAYERS;
    for (int i = 0; i < piece_count; i++) {
        const Piece *p = &pieces[i];
        if (kind_glows(p->g.kind) && kind_is_structure(p->g.kind) == structure) {
            draw_symbol(p, (p->bottom + (p->top - p->bottom) * part) * l->high,
                        top ? top_color(p, l->palette, l->glow) : slice_color(p, l->glow, part),
                        top, top || l->glow <= 0.0f ? gfx_quad : gfx_light);
        }
    }
}

/* Sean Howard's "ASCII 3D" (squidi.net, Three Hundred Mechanics no. 83): every symbol is a stack of
 * flat copies, each nearer one larger, away from the middle of the screen, and lighter. The lens
 * does the sizes, so a copy only needs its height. With no depth there is one copy, and the picture
 * is flat. */
static void draw_pieces(const ViewOptions *o, float slider)
{
    const float depth = scene_depth(o->depth, o->tied, slider),
                most = (float)DEPTH_DEFAULT / DEPTH_MOST;
    const Light l = { o->palette, glow_of(o), depth * HIGHEST * camera_distance,
                      depth < most ? 1.0f - depth / most : 0.0f };

    /* In four passes, so nothing important gets hidden: the ground and the light on it, the walls
     * with their doors, whatever stands in the rooms, and last the light, which goes on top of
     * everything. */
    for (int i = 0; i < piece_count; i++) {
        if (!kind_glows(pieces[i].g.kind)) {
            draw_symbol(&pieces[i], 0.0f, shade(pieces[i].color, 1.0f), true, gfx_quad);
        }
    }
    if (l.glow > 0.0f) {
        draw_light(&l, DAMP_FLOOR);
    }
    const int lowest = l.high > 0.0f ? 0 : LAYERS;
    for (int layer = lowest; layer <= LAYERS; layer++) {
        draw_layer(&l, layer, true);
    }
    for (int layer = lowest; layer <= LAYERS; layer++) {
        draw_layer(&l, layer, false);
    }
    if (l.glow > 0.0f) {
        draw_light(&l, DAMP_TOP);
    }
    /* The screen's own plane is a little above the middle of the walls: floors lie behind it, tops
     * before it. */
    gfx_draw_top_world(scene_background(o->palette), camera_distance, 0.6f * l.high,
                       slider * EYES * camera_distance / 15.0f);
}

static float clamp(float v, float low, float high)
{
    if (low > high) {
        return (low + high) * 0.5f;
    }
    return v < low ? low : v > high ? high : v;
}

/* To the player, but never much beyond the map's edges. */
static void glide(const Map *m, const ViewOptions *o, bool jump)
{
    static bool jump_waits; /* until there is a player to jump to */
    jump_waits |= jump;
    camera_distance += (zoom_distance[o->zoom] - camera_distance) * GLIDE;
    if (m->hero_x < 0 && !o->title) {
        return;
    }
    const float half_h = camera_distance * 0.5f, half_w = half_h * 400.0f / 240.0f,
                speed = jump_waits ? 1.0f : GLIDE;
    const float w = (float)m->width, h = (float)m->height * SQUARE_H;
    const float x =
        o->title ? o->center_x : clamp((float)m->hero_x + 0.5f, half_w - 1.0f, w + 1.0f - half_w);
    const float y =
        o->title ? o->center_y * SQUARE_H
                 : clamp(((float)m->hero_y + 0.5f) * SQUARE_H, half_h - 0.6f, h + 0.6f - half_h);
    camera_x += (x - camera_x) * speed;
    camera_y += (y - camera_y) * speed;
    jump_waits = false;
}

void top_draw_map(const Map *m, const ViewOptions *o, float slider, bool jump)
{
    static Glyph glyphs[SCENE_MAX];
    glide(m, o, jump);
    const float half_h = camera_distance * 0.5f, reach_x = half_h * 400.0f / 240.0f + 1.5f,
                reach_y = half_h + 2.0f;
    const int x0 = (int)floorf(camera_x - reach_x), x1 = (int)ceilf(camera_x + reach_x);
    const int y0 = (int)floorf((camera_y - reach_y) / SQUARE_H),
              y1 = (int)ceilf((camera_y + reach_y) / SQUARE_H);
    const int count = scene_build(m, o->symbols, (Part){ x0, y0, x1 - x0, y1 - y0 }, glyphs);
    piece_count = 0;
    for (int i = 0; i < count; i++) {
        const Glyph *g = &glyphs[i];
        const float x = (float)g->x + 0.5f - camera_x,
                    y = camera_y - ((float)g->y + 0.5f) * SQUARE_H;
        if (fabsf(x) < reach_x && fabsf(y) < reach_y) {
            add_piece((Piece){ *g, cell_color(o->palette, g->kind, g->color), x, y, 0.0f,
                               kind_height(g->kind), LETTER_W });
        }
    }
    draw_pieces(o, slider);
}

/* ---- the gravestone ---- */

/* The one Rogue draws. Its words are the game's; a game with more to say gets a higher stone. */
static const char *const stone_top[] = {
    "     __________     ",  "    /          \\    ", "   /    REST    \\   ",
    "  /      IN      \\  ", " /     PEACE      \\ ", "/                  \\",
};
#define STONE_TOP 6
#define STONE_WIDTH 20
#define STONE_LINES 5 /* that fit without making it higher, the name included */

static int stone_rows;

static void grave_text(const char *text, Kind kind, int row, float up, bool words,
                       const ViewOptions *o)
{
    const int n = (int)strlen(text);
    const bool low = kind == KIND_STAIRS || kind == KIND_ITEM;
    /* Letters stand as close as in a line of text: a picture made of letters breaks up on the
     * dungeon's wider squares. A long name gets narrower ones rather than run off the stone. */
    const float w =
        words && n > STONE_WIDTH - 2 ? LETTER_W * (STONE_WIDTH - 2) / (float)n : LETTER_W;
    for (int i = 0; i < n; i++) {
        if (text[i] > ' ') {
            add_piece((Piece){ .g = { .ch = (uint8_t)text[i], .kind = (uint8_t)kind, .text = true },
                               .color = kind_color(o->palette, kind),
                               .x = ((float)i - (float)(n - 1) * 0.5f) * w,
                               .y = ((float)stone_rows * 0.5f - (float)row) * SQUARE_H + up,
                               .bottom = words ? 0.7f : 0.0f, /* words lie on the stone's face */
                               .top = low ? 0.4f : 1.0f,
                               .w = w });
        }
    }
}

/* The stone itself, with its own letters standing on its face. */
static void draw_stone(const ViewOptions *o)
{
    static const char side[STONE_WIDTH + 1] = "|                  |";
    for (int y = 0; y < stone_rows; y++) {
        char row[STONE_WIDTH + 1], letters[8] = "";
        memcpy(row, y < STONE_TOP ? stone_top[y] : side, sizeof row);
        for (int x = 0, n = 0; x < STONE_WIDTH; x++) {
            if (row[x] >= 'A' && row[x] <= 'Z') {
                letters[n++] = row[x];
                row[x] = ' ';
            }
        }
        grave_text(row, KIND_WALL, y, 0.0f, false, o);
        grave_text(letters, KIND_HERO, y, 0.0f, true, o);
    }
    grave_text(" *      *  *  *        *", KIND_ITEM, stone_rows - 1, 0.0f, false, o);
    grave_text("________)/\\\\_//(\\/(/\\)/\\//\\/|_)_______", KIND_STAIRS, stone_rows, 0.0f, false,
               o);
}

/* The name and what follows take up some of the empty row above them, to stand clear of the flowers
 * and a little further from each other. */
static void draw_epitaph(const View *v, const ViewOptions *o)
{
    int row = STONE_TOP;
    grave_text(v->grave.name, KIND_HERO, row++, 0.9f, true, o);
    for (int i = 0; i < GRAVE_LINES; i++) {
        const char *line = v->grave.lines[i];
        if (line[0] == '\0') {
            continue;
        }
        const Kind kind = line[0] == '$' ? KIND_GOLD : line[0] == '!' ? KIND_MONSTER : KIND_HERO;
        grave_text(line + (line[0] == '!'), kind, row, 0.9f - 0.1f * (float)(row - STONE_TOP), true,
                   o);
        row++;
    }
}

void top_draw_grave(const View *v, const ViewOptions *o, float slider)
{
    int lines = 1;
    for (int i = 0; i < GRAVE_LINES; i++) {
        lines += v->grave.lines[i][0] != '\0';
    }
    const bool taller = lines > STONE_LINES;
    stone_rows = STONE_TOP + (taller ? lines : STONE_LINES) + 1;
    /* As near as on the title, and the middle of the stone in the middle of the screen. */
    const float far =
        zoom_distance[ZOOM_COUNT - 1] * (taller ? (float)(stone_rows + 3) / 15.0f : 1.0f);
    camera_distance += (far - camera_distance) * GLIDE;
    piece_count = 0;
    draw_stone(o);
    draw_epitaph(v, o);
    draw_pieces(o, slider);
}
