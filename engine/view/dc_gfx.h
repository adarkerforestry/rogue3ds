/* Draws textured rectangles on the two screens. One texture, one shader, one draw a view. */
#ifndef DC_GFX_H
#define DC_GFX_H

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    float x0, y0, x1, y1;
} Rect;
typedef struct {
    float x, y, z;
} Point;

/* ---- in the platform's own file ---- */

void gfx_start(void);
void gfx_stop(void);
/* Between these two, add rectangles and then draw what was added. */
void gfx_frame_begin(void);
void gfx_frame_end(void);
/* Draw everything added since the last draw. */
void gfx_draw_bottom(uint32_t background);
/* The world as seen from straight in front: distance to the floor (z is 0 there and grows toward
 * the player), and the z that sits in the screen's own plane. strength is how far apart the eyes
 * are, 0 for one eye only. */
void gfx_draw_top_world(uint32_t background, float distance, float screen_depth, float strength);
float gfx_gpu_ms(void);
int gfx_quads_used(void); /* in the frame before */

#define MAX_QUADS 16000 /* 4 corners each has to stay under 65536 */
typedef struct {
    float x, y, z, u, v;
    uint8_t color[4];
} Corner;
extern Corner *gfx_corners;     /* where this frame's go: filled in by the platform */
extern int gfx_used, gfx_drawn; /* rectangles */

/* ---- in dc_gfx.c ---- */

/* Corners are x0,y0 (top left) and x1,y1; uv is in texture pixels; color is 0xRRGGBBAA. */
void gfx_quad(Rect place, float z, Rect uv, uint32_t color);
void gfx_light(Rect place, float z, Rect uv,
               uint32_t color); /* added to what is there; AA is not used */
bool gfx_tiny(Rect place, int code,
              uint32_t color);            /* 4 by 5, or a multiple; false without such a letter */
void gfx_box(Rect place, uint32_t color); /* solid, for flat screens */
/* Any four corners: top left, bottom left, top right, bottom right. */
void gfx_quad4(const Point at[4], Rect uv, uint32_t color);
void gfx_light4(const Point at[4], Rect uv, uint32_t color);
void gfx_face(const Point at[4], uint32_t color); /* solid */

/* Where a symbol is in the texture: the large letter, and its halo with half a pixel left out on
 * every side, or the filter lets the neighbor's light in. False when there is no such symbol. */
bool gfx_letter_uv(int code, Rect *letter, Rect *halo);

/* A letter 8 by 16 on a flat screen, and the light around it. The codes from 128 on are the font's
 * box letters, see dc_atlas.h. light: 0 to 1. */
void gfx_char(float x, float y, int code, uint32_t color);
void gfx_char_light(float x, float y, int code, uint32_t color, float light);

#endif
