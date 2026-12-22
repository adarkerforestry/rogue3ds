/* What every symbol is, and the colors, heights and pictures of each kind of thing. */
#include "dc_look.h"

#include <stdlib.h>

#include "dc_atlas.h"

/* Whatever stands in a room is about as high as its walls. If it's much lower, the view from above
 * moves it away from the wall it stands beside; if higher, it looks like it's outside. In Neon:
 * blue tubes for the maze, pink for what can kill you, and the rest as far apart around the color
 * circle as they go. Floors stay dark violet: only the signs are bright. */
#define STANDS .glows = true
#define BUILT .glows = true, .structure = true

const KindLook rogue_kinds[KIND_COUNT] = {
    [KIND_FLOOR] = { 0.0f, { 96, 92, 112 }, { 92, 56, 172 }, 80 },
    [KIND_PASSAGE] = { 0.0f, { 112, 104, 126 }, { 128, 70, 226 }, 95 },
    [KIND_TRAP] = { 0.15f, { 232, 88, 200 }, { 255, 52, 52 }, 190, STANDS },
    [KIND_STAIRS] = { 0.3f, { 120, 232, 128 }, { 138, 255, 0 }, 205, STANDS },
    [KIND_DOOR_OPEN] = { 0.4f, { 184, 120, 68 }, { 212, 112, 20 }, 152, STANDS },
    [KIND_RUBBLE] = { 0.55f, { 150, 134, 116 }, { 136, 92, 224 }, 124, BUILT },
    [KIND_WATER] = { 0.0f, { 56, 104, 176 }, { 24, 84, 190 }, 90 },
    [KIND_PLANT] = { 0.5f, { 72, 150, 80 }, { 40, 150, 70 }, 110, STANDS },
    [KIND_ITEM] = { 0.7f, { 92, 208, 240 }, { 16, 254, 226 }, 205, STANDS },
    [KIND_GOLD] = { 0.7f, { 255, 216, 72 }, { 255, 232, 0 }, 205, STANDS },
    [KIND_VEIN] = { 0.95f, { 214, 184, 128 }, { 120, 180, 255 }, 168, BUILT, .wide = true },
    [KIND_WALL] = { 1.0f, { 168, 120, 80 }, { 40, 108, 255 }, 140, BUILT, .wide = true },
    [KIND_DOOR] = { 1.0f,
                    { 232, 140, 48 },
                    { 255, 140, 0 },
                    170,
                    BUILT }, /* no lower: the wall would cover it */
    [KIND_MONSTER] = { 1.03f, { 255, 92, 76 }, { 255, 24, 190 }, 235, STANDS },
    [KIND_HERO] = { 1.06f, { 255, 255, 255 }, { 255, 255, 255 }, 255, STANDS },
};

const KindLook moria_kinds[KIND_COUNT] = {
    [KIND_FLOOR] = { 0.0f, { 96, 92, 112 }, { 92, 56, 172 }, 78 },
    [KIND_PASSAGE] = { 0.0f, { 112, 104, 126 }, { 128, 70, 226 }, 95 },
    [KIND_TRAP] = { 0.15f, { 236, 84, 200 }, { 255, 52, 52 }, 192, STANDS },
    [KIND_STAIRS] = { 0.3f, { 116, 236, 128 }, { 138, 255, 0 }, 206, STANDS },
    [KIND_DOOR_OPEN] = { 0.4f, { 184, 120, 68 }, { 212, 112, 20 }, 152, STANDS },
    [KIND_RUBBLE] = { 0.55f, { 150, 134, 116 }, { 136, 92, 224 }, 124, BUILT, .wide = true },
    [KIND_WATER] = { 0.0f, { 56, 104, 176 }, { 24, 84, 190 }, 90 },
    [KIND_PLANT] = { 0.5f, { 72, 150, 80 }, { 40, 150, 70 }, 110, STANDS },
    [KIND_ITEM] = { 0.7f, { 88, 212, 244 }, { 16, 254, 226 }, 210, STANDS },
    [KIND_GOLD] = { 0.7f, { 255, 218, 68 }, { 255, 232, 0 }, 214, STANDS },
    [KIND_VEIN] = { 0.95f, { 214, 184, 128 }, { 120, 180, 255 }, 168, BUILT, .wide = true },
    [KIND_WALL] = { 1.0f, { 152, 112, 82 }, { 40, 108, 255 }, 142, BUILT, .wide = true },
    [KIND_DOOR] = { 1.0f, { 240, 144, 40 }, { 255, 140, 0 }, 180, BUILT, .wide = true },
    [KIND_MONSTER] = { 1.03f, { 255, 86, 72 }, { 255, 24, 190 }, 236, STANDS },
    [KIND_HERO] = { 1.06f, { 255, 255, 255 }, { 255, 255, 255 }, 255, STANDS },
};

static const DcLook *used;
static struct {
    uint8_t kind;
    int8_t tile;
} symbol[256];

static Kind kind_without_rule(const DcLook *look, int ch)
{
    if ((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z')) {
        return look->letters;
    }
    return ch > ' ' && (ch < 127 || look->dos_letters) ? look->others : KIND_NONE;
}

void look_use(const DcLook *look)
{
    used = look;
    for (int ch = 0; ch < 256; ch++) {
        symbol[ch].kind = (uint8_t)kind_without_rule(look, ch);
        symbol[ch].tile = TILE_NONE;
    }
    int rules = 0;
    while (look->rules[rules].symbols != NULL) {
        rules++;
    }
    while (rules-- > 0) { /* the first that has a symbol counts, so it comes last */
        for (const char *ch = look->rules[rules].symbols; *ch; ch++) {
            symbol[(uint8_t)*ch].kind = (uint8_t)look->rules[rules].kind;
            symbol[(uint8_t)*ch].tile = (int8_t)look->rules[rules].tile;
        }
    }
}

const DcLook *look_used(void) { return used; }

/* ---- colors ---- */

const char *const palette_names[PALETTE_COUNT] = { "By kind", "Green", "Amber",   "White",
                                                   "Neon",    "Red",   "Original" };
const char *const glow_names[GLOW_COUNT] = { "Off", "Low", "Normal", "High" };
const int glow_percent[GLOW_COUNT] = { 0, 30, 50, 80 };

/* Black and dark blue are lighter than a PC's: the background here is black too. */
const Color dos_colors[16] = {
    { 64, 64, 72 },    { 72, 96, 255 },   { 48, 176, 72 },  { 48, 176, 184 },
    { 208, 60, 52 },   { 184, 72, 184 },  { 184, 116, 48 }, { 176, 176, 184 },
    { 112, 112, 124 }, { 120, 152, 255 }, { 96, 248, 112 }, { 96, 240, 248 },
    { 255, 108, 92 },  { 255, 112, 248 }, { 255, 236, 88 }, { 255, 255, 255 },
};

int palette_count(void) { return used->own_colors ? PALETTE_COUNT : PALETTE_GAME; }

Color kind_color(int palette, Kind kind)
{
    static const Color phosphor[] = {
        [PALETTE_GREEN] = { 96, 255, 120 },
        [PALETTE_AMBER] = { 255, 180, 64 },
        [PALETTE_WHITE] = { 236, 240, 255 },
        /* The Virtual Boy's LEDs are a deeper red than a screen has: its own red alone is the
           nearest. */
        [PALETTE_RED] = { 255, 0, 0 },
    };
    const KindLook *k = &used->kinds[kind];
    if (palette == PALETTE_NEON) {
        return k->neon;
    }
    if (palette == PALETTE_KIND || palette == PALETTE_GAME) {
        return k->normal;
    }
    /* One phosphor: kinds differ only in this. Red is dark to the eye, and its low end would be
     * black. */
    const int b = palette == PALETTE_RED ? 64 + k->brightness * 3 / 4 : k->brightness;
    const Color p = phosphor[palette];
    return (Color){ (uint8_t)(p.r * b / 255), (uint8_t)(p.g * b / 255), (uint8_t)(p.b * b / 255) };
}

Color cell_color(int palette, Kind kind, int color)
{
    return palette == PALETTE_GAME && color > 0 ? dos_colors[(color - 1) & 15]
                                                : kind_color(palette, kind);
}

uint32_t scene_background(int palette)
{
    return palette == PALETTE_NEON  ? 0x0a0419ffu
           : palette == PALETTE_RED ? 0x000000ffu
                                    : 0x08070cffu;
}

int glow_choice(int percent)
{
    int best = 0;
    for (int i = 1; i < GLOW_COUNT; i++) {
        if (abs(glow_percent[i] - percent) < abs(glow_percent[best] - percent)) {
            best = i;
        }
    }
    return best;
}

float kind_height(Kind kind) { return used->kinds[kind].height; }
bool kind_glows(Kind kind) { return used->kinds[kind].glows; }
bool kind_is_structure(Kind kind) { return used->kinds[kind].structure; }

Color light_of(int palette, Kind kind, Color c)
{
    /* White light would fill the @ in. Next to the sign's colors a cool, weaker one still reads as
     * white. */
    if (palette == PALETTE_NEON && kind == KIND_HERO) {
        return (Color){ 60, 120, 190 };
    }
    return kind == KIND_HERO ? (Color){ c.r / 2, c.g / 2, c.b / 2 } : c;
}

Color hot(Color c, float glow, Kind kind)
{
    if (c.g == 0 && c.b == 0) { /* the red of one kind of light: it has no white to turn to */
        return c;
    }
    const float white = (used->kinds[kind].wide ? 0.2f : 0.45f) * glow;
    return (Color){ (uint8_t)(c.r + (255 - c.r) * white), (uint8_t)(c.g + (255 - c.g) * white),
                    (uint8_t)(c.b + (255 - c.b) * white) };
}

/* ---- symbols ---- */

Kind kind_of(int ch) { return symbol[ch & 255].kind; }
Kind cell_kind(const MapCell *c)
{
    return c->kind != KIND_NONE ? (Kind)c->kind : (Kind)symbol[c->ch].kind;
}
int symbol_tile(int ch) { return symbol[ch & 255].tile; }
bool symbols_are_pictures(int symbols) { return (symbols == 0) == used->pictures_first; }

bool symbols_are_typed(int symbols)
{
    bool choice = false;
    for (const SymbolRule *r = used->rules; r->symbols != NULL; r++) {
        choice |= r->tile != TILE_NONE;
    }
    return choice && !symbols_are_pictures(symbols);
}

int symbol_shown(int symbols, int ch)
{
    static const char *const letter[TILE_COUNT] = {
        [TILE_CROSS] = BOX_CROSS, [TILE_SHADE] = BOX_MEDIUM, [TILE_GRANITE] = BOX_FULL,
        [TILE_VEIN] = BOX_MEDIUM, [TILE_RUBBLE] = BOX_SHADE, [TILE_DOOR_CLOSED] = BOX_CROSS,
    };
    const int tile = symbol_tile(ch);
    if (!symbols_are_pictures(symbols) || tile == TILE_NONE) {
        return ch;
    }
    if (tile == TILE_JOINED) {
        return (uint8_t)(ch == '|' ? BOX_UPRIGHT[0] : BOX_LEVEL[0]);
    }
    return letter[tile] != NULL ? (uint8_t)letter[tile][0] : ch;
}

void text_symbols(int symbols, char *text)
{
    for (size_t i = 0; text[i]; i++) {
        const char before = i > 0 ? text[i - 1] : ' ', after = text[i + 1] ? text[i + 1] : ' ';
        const bool alone = (before == ' ' || before == '\n') && after == ' ',
                   quoted = before == '\'' && after == '\'';
        if (alone || quoted) {
            text[i] = (char)symbol_shown(symbols, (uint8_t)text[i]);
        }
    }
}

static Kind kind_at(const Map *m, int x, int y)
{
    return map_has(m, x, y) ? cell_kind(&m->cell[y * m->width + x]) : KIND_NONE;
}

/* Whoever stands in a doorway hides the door, but the wall still goes on there. */
static bool joins(const Map *m, int x, int y)
{
    Kind k = kind_at(m, x, y);
    if ((k == KIND_HERO || k == KIND_MONSTER) && m->cell[y * m->width + x].under != 0) {
        k = kind_of(m->cell[y * m->width + x].under);
    }
    return k == KIND_WALL || k == KIND_DOOR;
}

uint8_t map_joins(const Map *m, int x, int y)
{
    return (uint8_t)((joins(m, x, y - 1) ? JOIN_UP : 0) | (joins(m, x, y + 1) ? JOIN_DOWN : 0)
                     | (joins(m, x - 1, y) ? JOIN_LEFT : 0)
                     | (joins(m, x + 1, y) ? JOIN_RIGHT : 0));
}

static bool rock(const Map *m, int x, int y)
{
    const Kind k = kind_at(m, x, y);
    return k == KIND_WALL || k == KIND_VEIN;
}

int map_rock_around(const Map *m, int x, int y)
{
    return rock(m, x, y - 1) + rock(m, x, y + 1) + rock(m, x - 1, y) + rock(m, x + 1, y);
}

int joined_tile(bool upright, uint8_t j)
{
    const bool left = j & JOIN_LEFT, right = j & JOIN_RIGHT;
    if (upright) {
        return TILE_UPRIGHT;
    }
    if (left != right && (j & JOIN_DOWN)) {
        return right ? TILE_DOWN_RIGHT : TILE_DOWN_LEFT;
    }
    if (left != right && (j & JOIN_UP)) {
        return right ? TILE_UP_RIGHT : TILE_UP_LEFT;
    }
    return TILE_LEVEL;
}

/* ---- depth ---- */

float scene_depth(int depth, bool tied, float slider)
{
    return (float)depth / DEPTH_MOST * (tied ? slider : 1.0f);
}
