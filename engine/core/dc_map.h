/* What the player knows of the level: symbols on squares, and walls between squares. No 3DS types.
 */
#ifndef DC_MAP_H
#define DC_MAP_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef enum {
    KIND_NONE,
    KIND_FLOOR,
    KIND_PASSAGE,
    KIND_TRAP,
    KIND_STAIRS,
    KIND_DOOR_OPEN,
    KIND_RUBBLE,
    KIND_WATER,
    KIND_PLANT,
    KIND_ITEM,
    KIND_GOLD,
    KIND_VEIN,
    KIND_WALL,
    KIND_DOOR,
    KIND_MONSTER,
    KIND_HERO,
    KIND_COUNT
} Kind;

typedef struct {
    uint8_t ch;    /* 0 or a space: not known */
    uint8_t under; /* what the hero or a monster stands on, if it was seen; or 0 */
    uint8_t kind;  /* KIND_NONE asks the game's symbol table */
    uint8_t color; /* 1 to 16: the game's own color, a DOS or curses number plus one; 0 for none */
    uint8_t lit;   /* highlighted by the game */
    uint8_t edges; /* walls on this square's own sides, see EDGE() */
} MapCell;

enum { NORTH, EAST, SOUTH, WEST };
enum { EDGE_NONE, EDGE_WALL, EDGE_DOOR, EDGE_ARCH };
/* Two bits a side. Games whose walls fill squares leave this alone. */
#define EDGE(side, what) ((uint8_t)((what) << ((side) * 2)))
static inline int edge_of(uint8_t edges, int side) { return edges >> (side * 2) & 3; }

#define MAP_CELLS_MAX 20000 /* 198x66 and 256x78 both fit */
#define MAP_WIDTH_MAX 256

typedef struct {
    int width, height;
    int hero_x, hero_y; /* hero_x is negative while the hero isn't shown */
    int heading;        /* NORTH and so on, for the first person view */
    int level;          /* any number that changes with the level: the camera jumps then */
    int panel_x, panel_y, panel_w,
        panel_h;                 /* the part the game's own screen shows; all of it if w is 0 */
    MapCell cell[MAP_CELLS_MAX]; /* row after row, `width` in each */
} Map;

void map_clear(Map *m, int width, int height); /* sizes beyond the limits are cut */
void map_copy(Map *to, const Map *from);       /* only the cells in use */
static inline bool map_has(const Map *m, int x, int y)
{
    return x >= 0 && y >= 0 && x < m->width && y < m->height;
}
static inline MapCell *map_at(Map *m, int x, int y) { return &m->cell[y * m->width + x]; }
static inline int map_ch(const Map *m, int x, int y)
{
    return map_has(m, x, y) ? m->cell[y * m->width + x].ch : 0;
}

/* Puts a symbol there and keeps what was under it when someone steps on it. */
void map_put(Map *m, int x, int y, int ch, Kind kind);

/* The first step of the shortest known way to the nearest square that `goal` accepts, as a
 * direction 0 to 7 clockwise from north, or -1. step_ok says which squares can be walked on. */
typedef bool (*MapTest)(const MapCell *c, Kind kind);
typedef Kind (*MapKindOf)(int ch);
int map_way(const Map *m, MapKindOf kind_of, MapTest goal, bool slanted);

#endif
