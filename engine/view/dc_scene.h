/* Symbols of the map, ready to be drawn on either screen. */
#ifndef DC_SCENE_H
#define DC_SCENE_H

#include "dc_gfx.h"
#include "dc_look.h"
#include "dc_view.h"

typedef struct {
    int16_t x, y; /* square on the map */
    uint8_t ch, kind, color;
    bool lit;       /* highlighted by the game */
    bool text;      /* drawn as the letter it is, with only the color of its kind */
    uint8_t joins;  /* TILE_JOINED only: JOIN_ bits */
    uint8_t around; /* dense walls only: how many of the four neighbors are rock */
    int8_t tile;    /* the picture that stands for it now, or TILE_NONE */
} Glyph;

#define SCENE_MAX 2600 /* the widest picture has 37 by 21 squares, and the panel 80 by 22 */
typedef struct {
    int x, y, w, h;
} Part; /* in squares of the map */
/* The symbols of a part of the map, cut to what the map has. Returns how many. */
int scene_build(const Map *m, int symbols, Part part, Glyph out[SCENE_MAX]);

/* The light around one. at: the middle of its square. right, down: how far one square's width goes
 * along each axis, so that it works on the map above, where y grows upward, and on the one below.
 */
void glow_add(const Glyph *g, Point at, float right, float down, uint32_t color);

typedef struct {
    int palette;               /* PALETTE_, in dc_look.h */
    int glow_neon, glow_other; /* in percent: for Neon, and for the other colors */
    int zoom;                  /* 0 close, 1 medium, 2 wide */
    int symbols;               /* 0 or 1 */
    int depth;                 /* 0 to DEPTH_MOST */
    bool tied;                 /* the depth follows the 3D slider */
    bool title;                /* the picture stays in the middle of the screen */
    float center_x, center_y;
} ViewOptions;
#define ZOOM_COUNT 3
float glow_of(const ViewOptions *o); /* 0 for none, 1 for all of it, and up to 2 */

/* The dungeon, with the camera gliding after the player. jump puts it over the player at once; how
 * near it is always changes smoothly. */
void top_draw_map(const Map *m, const ViewOptions *o, float slider, bool jump);
/* The gravestone, built like the dungeon. */
void top_draw_grave(const View *v, const ViewOptions *o, float slider);
/* The same dungeon from inside, in lines. In dc_wire.c. */
void top_draw_wire(const Map *m, const ViewOptions *o, float slider, bool jump);

#endif
