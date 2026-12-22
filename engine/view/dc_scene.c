/* From the map to the symbols that both screens draw. */
#include "dc_scene.h"

#include "dc_atlas.h"

float glow_of(const ViewOptions *o)
{
    return (float)(o->palette == PALETTE_NEON ? o->glow_neon : o->glow_other) / 100.0f;
}

static Glyph make_glyph(const Map *m, int x, int y, Kind kind, bool pictures)
{
    const MapCell *c = &m->cell[y * m->width + x];
    const int tile = pictures && kind == kind_of(c->ch) ? symbol_tile(c->ch) : TILE_NONE;
    Glyph g = { .x = (int16_t)x,
                .y = (int16_t)y,
                .ch = c->ch,
                .kind = (uint8_t)kind,
                .color = c->color,
                .lit = c->lit != 0 };
    if (look_used()->dense_walls && (kind == KIND_WALL || kind == KIND_VEIN)) {
        g.around = (uint8_t)map_rock_around(m, x, y);
    }
    if (symbol_tile(c->ch) == TILE_JOINED) {
        g.joins = map_joins(m, x, y);
    }
    g.tile = (int8_t)(tile == TILE_JOINED ? joined_tile(c->ch == '|', g.joins) : tile);
    return g;
}

int scene_build(const Map *m, int symbols, Part part, Glyph out[SCENE_MAX])
{
    const bool pictures = symbols_are_pictures(symbols);
    const int left = part.x < 0 ? 0 : part.x,
              right = part.x + part.w > m->width ? m->width : part.x + part.w;
    const int top = part.y < 0 ? 0 : part.y,
              bottom = part.y + part.h > m->height ? m->height : part.y + part.h;
    int n = 0;
    for (int y = top; y < bottom; y++) {
        for (int x = left; x < right && n < SCENE_MAX; x++) {
            const MapCell *c = &m->cell[y * m->width + x];
            const Kind kind = cell_kind(c);
            if (kind != KIND_NONE && c->ch != 0 && c->ch != ' ') {
                out[n++] = make_glyph(m, x, y, kind, pictures);
            }
        }
    }
    return n;
}

/* Where the halo of a picture is, or false for a letter's. */
static bool tile_halo(const Glyph *g, Rect *uv)
{
    int number, left = 0;
    if (g->text || g->tile == TILE_NONE || g->tile == TILE_SHADE) {
        return false;
    }
    if (g->tile >= TILE_GRANITE) {
        number = g->tile - TILE_GRANITE;
        left = ATLAS_TILE_GLOW_X;
    } else if (g->tile == TILE_CROSS) {
        number = JOIN_UP | JOIN_DOWN | JOIN_LEFT | JOIN_RIGHT;
    } else {
        number =
            g->joins | (g->ch == '|' ? JOIN_UP | JOIN_DOWN : 0); /* drawn full height either way */
    }
    const float u = (float)(left + number * GLOW_CELL_W), v = ATLAS_WALL_GLOW_Y;
    *uv = (Rect){ u + 0.5f, v + 0.5f, u + GLOW_CELL_W - 0.5f, v + GLOW_CELL_H - 0.5f };
    return true;
}

void glow_add(const Glyph *g, Point at, float right, float down, uint32_t color)
{
    const float w = (GLOW_CELL_W * 0.5f - 0.5f) * GLOW_PIXEL * right,
                h = (GLOW_CELL_H * 0.5f - 0.5f) * GLOW_PIXEL * down;
    Rect unused, uv;
    if (tile_halo(g, &uv) || gfx_letter_uv(g->ch, &unused, &uv)) {
        gfx_light((Rect){ at.x - w, at.y - h, at.x + w, at.y + h }, at.z, uv, color);
    }
}
