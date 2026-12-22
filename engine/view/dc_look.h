/* Colors, heights and symbols. The same tables serve both screens and both views. No 3DS types. */
#ifndef DC_LOOK_H
#define DC_LOOK_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "dc_map.h"

typedef struct {
    uint8_t r, g, b;
} Color;
/* As the drawing functions take it, 0xRRGGBBAA. light: 1 for the color itself; more stops at white.
 */
static inline uint32_t lit_part(uint8_t part, float light)
{
    const uint32_t lit = (uint32_t)((float)part * light);
    return lit < 255 ? lit : 255;
}
static inline uint32_t shade(Color c, float light)
{
    return lit_part(c.r, light) << 24 | lit_part(c.g, light) << 16 | lit_part(c.b, light) << 8
           | 255u;
}
static inline uint32_t fainter(uint32_t color, uint32_t alpha)
{
    return (color & 0xffffff00u) | alpha;
}

typedef struct {
    float height; /* 0 at the floor, 1 at the top of the walls */
    Color normal, neon;
    uint8_t brightness; /* on a screen with one phosphor, out of 255 */
    bool glows;         /* the ground does not: hundreds of small halos would only turn it gray */
    bool structure;     /* part of the building: drawn first, bright all the way down */
    bool wide;          /* wide enough to show its color even when lit */
} KindLook;

/* The two houses' styles. A game can also bring a table of its own. */
extern const KindLook rogue_kinds[KIND_COUNT], moria_kinds[KIND_COUNT];

/* Which symbols are what, and which are drawn as pictures when the player wants that. */
#define TILE_NONE (-1)
#define TILE_JOINED 100 /* the piece of a double line that meets its neighbors */
typedef struct {
    const char *symbols; /* each of them */
    Kind kind;
    int tile; /* TILE_ in dc_atlas.h, TILE_JOINED or TILE_NONE */
} SymbolRule;

typedef struct {
    const KindLook *kinds;
    const SymbolRule *rules;     /* the first that has the symbol counts; up to a NULL */
    Kind letters, others;        /* of A-Z and a-z, and of printable symbols without a rule */
    const char *symbols_name[2]; /* the setting's two choices, the default first */
    bool pictures_first;         /* the default is the one with pictures */
    bool dense_walls;            /* walls fill squares: where many meet, each shines less */
    bool own_colors;             /* offers the game's own 16 colors as a palette */
    bool dos_letters;            /* codes 1-31 and 127-255 are CP437 */
} DcLook;

void look_use(const DcLook *look); /* before anything below */

enum {
    PALETTE_KIND,
    PALETTE_GREEN,
    PALETTE_AMBER,
    PALETTE_WHITE,
    PALETTE_NEON,
    PALETTE_RED,
    PALETTE_GAME,
    PALETTE_COUNT
};
extern const char *const palette_names[PALETTE_COUNT];
const DcLook *look_used(void);
int palette_count(void); /* without PALETTE_GAME unless the game has colors */
Color kind_color(int palette, Kind kind);
Color cell_color(int palette, Kind kind, int color); /* color as in MapCell */
extern const Color dos_colors[16];
uint32_t scene_background(int palette); /* 0xRRGGBBAA, the same on both screens */

/* How strongly things shine, in percent. */
#define GLOW_SLIDER 0
#define GLOW_MOST 200
enum { GLOW_OFF, GLOW_LOW, GLOW_NORMAL, GLOW_HIGH, GLOW_COUNT };
extern const char *const glow_names[GLOW_COUNT];
extern const int glow_percent[GLOW_COUNT];
int glow_choice(int percent); /* the nearest one */
float kind_height(Kind kind);
bool kind_glows(Kind kind);
bool kind_is_structure(Kind kind);
Color light_of(int palette, Kind kind, Color c); /* the color of its halo */
/* A lit tube is nearly white inside; its color is in the light around it. */
Color hot(Color c, float glow, Kind kind);

Kind kind_of(int ch);
Kind cell_kind(const MapCell *c);
int symbol_tile(int ch);                /* TILE_, TILE_JOINED or TILE_NONE */
bool symbols_are_pictures(int symbols); /* symbols: the setting, 0 or 1 */
bool symbols_are_typed(
    int symbols); /* letters were chosen over pictures: frames and bars follow them */
int symbol_shown(int symbols, int ch); /* the 8x16 font's code for a map symbol */
void text_symbols(int symbols,
                  char *text); /* the same for every one of them that stands alone or in quotes */

enum { JOIN_UP = 1, JOIN_DOWN = 2, JOIN_LEFT = 4, JOIN_RIGHT = 8 };
uint8_t map_joins(const Map *m, int x, int y); /* the sides where a wall or door goes on */
int map_rock_around(const Map *m, int x,
                    int y); /* how many of the four neighbors are solid, 0 to 4 */
int joined_tile(bool upright, uint8_t joins);

/* The depth setting goes from 0 to 10, and is kept in tenths. */
#define DEPTH_ONE 10
#define DEPTH_MOST (10 * DEPTH_ONE)
#define DEPTH_DEFAULT (8 * DEPTH_ONE)
/* How deep the dungeon is, 0 to 1. Tied to the slider, it is flat when the slider is down. */
float scene_depth(int depth, bool tied, float slider);

#endif
