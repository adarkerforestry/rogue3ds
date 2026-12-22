/* The font texture made by tools/make_atlas.py; the places here match that file. */
#ifndef DC_ATLAS_H
#define DC_ATLAS_H

#include <stdint.h>

#define ATLAS_W 1024
#define ATLAS_H 512
#define ATLAS_FIRST 32
#define ATLAS_LAST 126
#define ATLAS_COLUMNS 16
#define ATLAS_WHITE_X 508 /* the middle of the solid block */
#define ATLAS_WHITE_Y 248

/* Letters: 16x32 at 0,0 and 8x16 at 256,0. */
#define ATLAS_SMALL_X 256

/* Letters of 3x5 for the map on the bottom screen, at 384,0 and 8 apart. */
#define ATLAS_TINY_X 384
#define ATLAS_TINY_STEP 8
#define ATLAS_TINY_W 4 /* with the empty column between two of them */
#define ATLAS_TINY_H 5

/* Halos: the large letters and the 16 ways a wall can join (JOIN_ bits), blurred at half size, each
 * in the middle of a cell wide enough for the light around it. */
#define GLOW_CELL_W 24
#define GLOW_CELL_H 32
#define GLOW_PIXEL 0.09375f /* of a map square, for one pixel of a halo */
#define ATLAS_GLOW_Y 256
#define ATLAS_WALL_GLOW_Y 448
#define ATLAS_BOX_GLOW_Y 480
#define ATLAS_TILE_GLOW_X 384 /* of the block tiles, from TILE_GRANITE on */
#define ATLAS_TILE_GLOW_Y 448

/* Letters for boxes and bars, 8x16 only. In a string, write them as these codes. */
#define ATLAS_BOX_FIRST 128
#define ATLAS_BOX_LAST 142
#define BOX_TOP_LEFT "\x80"
#define BOX_LEVEL "\x81"
#define BOX_TOP_RIGHT "\x82"
#define BOX_UPRIGHT "\x83"
#define BOX_BOTTOM_LEFT "\x84"
#define BOX_BOTTOM_RIGHT "\x85"
#define BOX_LABEL_LEFT "\x86"  /* the line stops here for a label, */
#define BOX_LABEL_RIGHT "\x87" /* and goes on here */
#define BOX_FULL "\x88"
#define BOX_HALF "\x89"
#define BOX_SHADE "\x8a"
#define BOX_UP "\x8b"
#define BOX_DOWN "\x8c"
#define BOX_MEDIUM "\x8d"
#define BOX_CROSS "\x8e"

/* Map symbols drawn as pictures, one map square each: joined double lines, then solid blocks. */
#define ATLAS_TILE_Y 196
#define ATLAS_TILE_W 16
#define ATLAS_TILE_H 20
#define ATLAS_TILE_STEP 20
enum {
    TILE_LEVEL,
    TILE_UPRIGHT,
    TILE_DOWN_RIGHT,
    TILE_DOWN_LEFT,
    TILE_UP_RIGHT,
    TILE_UP_LEFT,
    TILE_CROSS,
    TILE_SHADE,
    TILE_GRANITE,
    TILE_VEIN,
    TILE_RUBBLE,
    TILE_DOOR_CLOSED,
    TILE_SHOP,
    TILE_COUNT
};

/* A soft line: bright along its middle, dark at both long sides. The profile runs along x. */
#define ATLAS_LINE_X 384
#define ATLAS_LINE_Y 256
#define ATLAS_LINE_W 32
#define ATLAS_LINE_H 16

/* The DOS character set (CP437) beyond plain ASCII, for games that draw with it: codes 0 to 31 and
 * 127 to 255, in that order. Large letters 16x32 in 32 columns, halos in 21. */
#define ATLAS_DOS_X 512
#define ATLAS_DOS_COLUMNS 32
#define ATLAS_DOS_GLOW_X 512
#define ATLAS_DOS_GLOW_Y 256
#define ATLAS_DOS_GLOW_COLUMNS 21
static inline int atlas_dos_index(int code) { return code < 32 ? code : code - 95; }

extern const uint32_t atlas_pixels[ATLAS_W * ATLAS_H / 4];

#endif
