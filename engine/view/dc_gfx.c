/* Fills the list of rectangles that the platform draws, and knows where each picture is in the
 * texture. */
#include "dc_gfx.h"

#include <stddef.h>
#include <string.h>

#include "dc_atlas.h"
#include "dc_look.h"

Corner *gfx_corners;
int gfx_used, gfx_drawn;

static void add4(const Point at[4], Rect uv, const uint8_t rgba[4])
{
    if (gfx_used >= MAX_QUADS) {
        return;
    }
    Corner *c = &gfx_corners[(ptrdiff_t)gfx_used++ * 4];
    const float u0 = uv.x0 / ATLAS_W, u1 = uv.x1 / ATLAS_W;
    const float v0 = 1.0f - uv.y0 / ATLAS_H, v1 = 1.0f - uv.y1 / ATLAS_H;
    c[0] = (Corner){ at[0].x, at[0].y, at[0].z, u0, v0, { 0 } };
    c[1] = (Corner){ at[1].x, at[1].y, at[1].z, u0, v1, { 0 } };
    c[2] = (Corner){ at[2].x, at[2].y, at[2].z, u1, v0, { 0 } };
    c[3] = (Corner){ at[3].x, at[3].y, at[3].z, u1, v1, { 0 } };
    for (int i = 0; i < 4; i++) {
        memcpy(c[i].color, rgba, 4);
    }
}

/* Paint has its color times its alpha; light has color and no alpha, so nothing behind it goes
 * away. */
void gfx_quad4(const Point at[4], Rect uv, uint32_t color)
{
    const uint32_t a = color & 255;
    const uint8_t rgba[4] = { (uint8_t)((color >> 24) * a / 255),
                              (uint8_t)((color >> 16 & 255) * a / 255),
                              (uint8_t)((color >> 8 & 255) * a / 255), (uint8_t)a };
    add4(at, uv, rgba);
}

void gfx_light4(const Point at[4], Rect uv, uint32_t color)
{
    const uint8_t rgba[4] = { (uint8_t)(color >> 24), (uint8_t)(color >> 16), (uint8_t)(color >> 8),
                              0 };
    add4(at, uv, rgba);
}

static void corners(Rect r, float z, Point at[4])
{
    at[0] = (Point){ r.x0, r.y0, z };
    at[1] = (Point){ r.x0, r.y1, z };
    at[2] = (Point){ r.x1, r.y0, z };
    at[3] = (Point){ r.x1, r.y1, z };
}

void gfx_quad(Rect place, float z, Rect uv, uint32_t color)
{
    Point at[4];
    corners(place, z, at);
    gfx_quad4(at, uv, color);
}

void gfx_light(Rect place, float z, Rect uv, uint32_t color)
{
    Point at[4];
    corners(place, z, at);
    gfx_light4(at, uv, color);
}

static const Rect white = { ATLAS_WHITE_X, ATLAS_WHITE_Y, ATLAS_WHITE_X, ATLAS_WHITE_Y };
void gfx_box(Rect place, uint32_t color) { gfx_quad(place, 0.5f, white, color); }
void gfx_face(const Point at[4], uint32_t color) { gfx_quad4(at, white, color); }

/* ---- letters ---- */

/* Pictures of one size in rows, one after another. */
typedef struct {
    int left, top, columns, w, h;
} Sheet;
static const Sheet large = { 0, 0, ATLAS_COLUMNS, 16, 32 },
                   small = { ATLAS_SMALL_X, 0, ATLAS_COLUMNS, 8, 16 },
                   halos = { 0, ATLAS_GLOW_Y, ATLAS_COLUMNS, GLOW_CELL_W, GLOW_CELL_H },
                   box_halos = { 0, ATLAS_BOX_GLOW_Y, ATLAS_COLUMNS, GLOW_CELL_W, GLOW_CELL_H },
                   dos = { ATLAS_DOS_X, 0, ATLAS_DOS_COLUMNS, 16, 32 },
                   dos_halos = { ATLAS_DOS_GLOW_X, ATLAS_DOS_GLOW_Y, ATLAS_DOS_GLOW_COLUMNS,
                                 GLOW_CELL_W, GLOW_CELL_H };

static Rect picture(const Sheet *s, int number, float less)
{
    const int x = s->left + number % s->columns * s->w, y = s->top + number / s->columns * s->h;
    return (Rect){ (float)x + less, (float)y + less, (float)(x + s->w) - less,
                   (float)(y + s->h) - less };
}

bool gfx_letter_uv(int code, Rect *letter, Rect *halo)
{
    if (code <= 0 || code == ' ' || code > 255) {
        return false;
    }
    const bool plain = code >= ATLAS_FIRST && code <= ATLAS_LAST;
    const int number = plain ? code - ATLAS_FIRST : atlas_dos_index(code);
    *letter = picture(plain ? &large : &dos, number, 0.5f);
    *halo = picture(plain ? &halos : &dos_halos, number, 0.5f);
    return true;
}

bool gfx_tiny(Rect place, int code, uint32_t color)
{
    if (code <= ATLAS_FIRST || code > ATLAS_LAST) {
        return false;
    }
    const float x = (float)(ATLAS_TINY_X + (code - ATLAS_FIRST) % ATLAS_COLUMNS * ATLAS_TINY_STEP);
    const float y = (float)((code - ATLAS_FIRST) / ATLAS_COLUMNS * ATLAS_TINY_STEP);
    gfx_quad(place, 0.5f, (Rect){ x, y, x + ATLAS_TINY_W, y + ATLAS_TINY_H }, color);
    return true;
}

static bool is_box(int code) { return code >= ATLAS_BOX_FIRST && code <= ATLAS_BOX_LAST; }
static bool in_small_font(int code)
{
    return (code > ATLAS_FIRST && code <= ATLAS_LAST) || is_box(code);
}

void gfx_char(float x, float y, int code, uint32_t color)
{
    if (in_small_font(code)) {
        gfx_quad((Rect){ x, y, x + 8, y + 16 }, 0.5f, picture(&small, code - ATLAS_FIRST, 0),
                 color);
    }
}

/* The halo of a large letter also fits the small font: they are the same design, and a halo is too
 * soft to show the difference. A pixel of it is a screen pixel here. */
void gfx_char_light(float x, float y, int code, uint32_t color, float light)
{
    if (light <= 0.0f || !in_small_font(code)) {
        return;
    }
    const Color c = { (uint8_t)(color >> 24), (uint8_t)(color >> 16), (uint8_t)(color >> 8) };
    const float half_w = GLOW_CELL_W * 0.5f - 0.5f, half_h = GLOW_CELL_H * 0.5f - 0.5f;
    x += 4;
    y += 8;
    gfx_light((Rect){ x - half_w, y - half_h, x + half_w, y + half_h }, 0.5f,
              is_box(code) ? picture(&box_halos, code - ATLAS_BOX_FIRST, 0.5f)
                           : picture(&halos, code - ATLAS_FIRST, 0.5f),
              shade(c, light));
}
