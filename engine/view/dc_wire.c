/* The top screen from inside the dungeon, in lines, as the first wireframe games drew it. */
#include <math.h>
#include <stdlib.h>

#include "dc_atlas.h"
#include "dc_gfx.h"
#include "dc_scene.h"

/* A square is 4 units: the lens cuts off what is nearer than 1. The eye is in the middle of its
 * height, and a little behind the middle of the square, so that the walls beside it are in the
 * picture. */
#define SQUARE 4.0f
#define WALL_H 3.2f
#define BEHIND 0.42f
#define NEAR 1.05f
#define FAR_SQUARES 9
#define QUARTER 1.57079633f /* of a turn */
#define GLIDE 0.24f
#define FOCUS 5.0f   /* what is this far away sits in the screen's own plane */
#define EYES 0.16f   /* half the distance between them, at full depth and slider */
#define LINE 0.0042f /* half a line's width, for something one unit away */

#define FACES_MAX 1400
typedef struct {
    Point at[4]; /* top left, bottom left, top right, bottom right; z is how far ahead */
    float distance;
    uint8_t edge, ch, kind, color; /* a wall or door, or else a thing standing there */
} Face;
static Face faces[FACES_MAX];
static int face_count;

static float eye_x, eye_y, angle, cosine = 1.0f, sine;

static Point ahead(float x, float y, float up)
{
    x -= eye_x;
    y -= eye_y;
    return (Point){ (x * cosine + y * sine) * SQUARE, up,
                    (x * sine - y * cosine) * SQUARE + BEHIND * SQUARE };
}

/* What is between the lens and the eye would come out behind it. */
static bool cut(Point *a, Point *b)
{
    if (a->z < NEAR && b->z < NEAR) {
        return false;
    }
    Point *behind = a->z < NEAR ? a : b, *before = a->z < NEAR ? b : a;
    if (behind->z < NEAR) {
        const float part = (NEAR - behind->z) / (before->z - behind->z);
        behind->x += (before->x - behind->x) * part;
        behind->y += (before->y - behind->y) * part;
        behind->z = NEAR;
    }
    return true;
}

static Point seen(Point p) { return (Point){ p.x, p.y, -p.z }; }

/* From one end to the other, w to each side and e beyond the ends, as wide on the screen near and
 * far. */
typedef struct {
    Point a, b;
    float x, y;
} Line; /* x, y: along it on the screen, half a line's width long */
static void line_corners(const Line *l, float w, float e, Point at[4])
{
    const float across_x = -l->y * w, across_y = l->x * w, along_x = l->x * e, along_y = l->y * e;
    const Point *a = &l->a, *b = &l->b;
    at[0] = seen(
        (Point){ a->x + (across_x - along_x) * a->z, a->y + (across_y - along_y) * a->z, a->z });
    at[1] = seen(
        (Point){ b->x + (across_x + along_x) * b->z, b->y + (across_y + along_y) * b->z, b->z });
    at[2] = seen(
        (Point){ a->x - (across_x + along_x) * a->z, a->y - (across_y + along_y) * a->z, a->z });
    at[3] = seen(
        (Point){ b->x - (across_x - along_x) * b->z, b->y - (across_y - along_y) * b->z, b->z });
}

static void line(Point a, Point b, Color c, float light, float glow)
{
    static const Rect soft = { ATLAS_LINE_X + 0.5f, ATLAS_LINE_Y + 0.5f,
                               ATLAS_LINE_X + ATLAS_LINE_W - 0.5f,
                               ATLAS_LINE_Y + ATLAS_LINE_H - 0.5f };
    if (!cut(&a, &b)) {
        return;
    }
    const float x = b.x / b.z - a.x / a.z, y = b.y / b.z - a.y / a.z, length = sqrtf(x * x + y * y);
    if (length < 0.0005f) {
        return;
    }
    const Line l = { a, b, x * (LINE / length), y * (LINE / length) };
    Point at[4];
    if (glow > 0.0f) {
        line_corners(&l, 9.0f, 0.0f, at);
        gfx_light4(at, soft, shade(c, light * 0.75f * glow));
    }
    line_corners(&l, 1.0f, 1.0f, at); /* a little longer: corners close */
    gfx_face(at, shade(hot(c, glow, KIND_WALL), light));
}

static void add_wall(float x0, float y0, float x1, float y1, int edge)
{
    if (face_count >= FACES_MAX) {
        return;
    }
    const Point a = ahead(x0, y0, 0), b = ahead(x1, y1, 0);
    if (a.z < NEAR && b.z < NEAR) {
        return;
    }
    const float x = (a.x + b.x) / 2, z = (a.z + b.z) / 2, h = WALL_H / 2;
    faces[face_count++] =
        (Face){ { { a.x, h, a.z }, { a.x, -h, a.z }, { b.x, h, b.z }, { b.x, -h, b.z } },
                x * x + z * z,
                (uint8_t)edge,
                0,
                0,
                0 };
}

static float thing_height(Kind kind)
{
    return kind == KIND_MONSTER ? 2.7f : kind == KIND_STAIRS || kind == KIND_DOOR ? 2.4f : 1.5f;
}

/* underfoot: the hero stands on it. It is small then, or it would hide everything else. */
static void add_thing(int x, int y, const MapCell *c, bool underfoot)
{
    const Point p = ahead((float)x + 0.5f, (float)y + 0.5f, 0);
    if (face_count >= FACES_MAX || p.z < NEAR * 1.6f) {
        return;
    }
    const uint8_t ch = underfoot ? c->under : c->ch;
    const Kind kind = underfoot ? kind_of(ch) : cell_kind(c);
    const float high = underfoot ? 0.7f : thing_height(kind), w = high / 4;
    const float down = underfoot ? -0.95f : -WALL_H / 2, up = down + high;
    faces[face_count++] = (Face){ { { p.x - w, up, p.z },
                                    { p.x - w, down, p.z },
                                    { p.x + w, up, p.z },
                                    { p.x + w, down, p.z } },
                                  p.x * p.x + p.z * p.z,
                                  0,
                                  ch,
                                  (uint8_t)kind,
                                  underfoot ? 0 : c->color };
}

static bool solid(const Map *m, int x, int y)
{
    if (!map_has(m, x, y)) {
        return false;
    }
    const MapCell *c = &m->cell[y * m->width + x];
    const Kind k = cell_kind(c);
    return c->ch != ' ' && (k == KIND_WALL || k == KIND_VEIN || k == KIND_DOOR || k == KIND_RUBBLE);
}

/* What is on one side of a square: a wall of its own, or the solid square beyond it. */
static int edge_to(const Map *m, int x, int y, int side)
{
    static const int dx[4] = { 0, 1, 0, -1 }, dy[4] = { -1, 0, 1, 0 };
    const int own = edge_of(m->cell[y * m->width + x].edges, side), nx = x + dx[side],
              ny = y + dy[side];
    if (own != EDGE_NONE || !solid(m, nx, ny)) {
        return own;
    }
    return cell_kind(&m->cell[ny * m->width + nx]) == KIND_DOOR ? EDGE_DOOR : EDGE_WALL;
}

/* The walls and things around one square that isn't solid itself. */
static void look_around(const Map *m, int x, int y)
{
    static const float corner[4][4] = {
        { 0, 0, 1, 0 }, { 1, 0, 1, 1 }, { 1, 1, 0, 1 }, { 0, 1, 0, 0 }
    };
    const MapCell *c = &m->cell[y * m->width + x];
    if ((c->ch == 0 && c->edges == 0) || solid(m, x, y)) {
        return;
    }
    for (int side = NORTH; side <= WEST; side++) {
        const int edge = edge_to(m, x, y, side);
        const float *at = corner[side], left = (float)x, top = (float)y;
        if (edge != EDGE_NONE) {
            add_wall(left + at[0], top + at[1], left + at[2], top + at[3], edge);
        }
    }
    const bool hero = cell_kind(c) == KIND_HERO;
    const int ch = hero ? c->under : c->ch;
    if (ch > ' ' && (hero ? kind_of(ch) : cell_kind(c)) > KIND_PASSAGE) {
        add_thing(x, y, c, hero);
    }
}

static int farthest_first(const void *a, const void *b)
{
    const float p = ((const Face *)a)->distance, q = ((const Face *)b)->distance;
    return p < q ? 1 : p > q ? -1 : 0;
}

/* Between the two uprights of a face, at a part of its width and height. */
static Point between(const Face *f, float across, float up)
{
    const Point *a = &f->at[1], *b = &f->at[3];
    return (Point){ a->x + (b->x - a->x) * across, a->y + (f->at[0].y - a->y) * up,
                    a->z + (b->z - a->z) * across };
}

static void draw_wall(const Face *f, const ViewOptions *o, float light, float glow)
{
    const Color wall = kind_color(o->palette, KIND_WALL), door = kind_color(o->palette, KIND_DOOR);
    Point a = f->at[0], b = f->at[2];
    if (!cut(&a, &b)) {
        return;
    }
    /* A wall hides what is behind it, and has a trace of its color: that way it reads as a surface.
     */
    if (f->edge != EDGE_ARCH) {
        const uint32_t back = scene_background(o->palette);
        const Point at[4] = { seen(a), seen((Point){ a.x, -a.y, a.z }), seen(b),
                              seen((Point){ b.x, -b.y, b.z }) };
        gfx_face(at, back + (shade(wall, 0.09f * light) & 0xffffff00u));
    }
    line(f->at[0], f->at[2], wall, light, glow);
    line(f->at[1], f->at[3], wall, light, glow);
    line(f->at[0], f->at[1], wall, light, glow);
    line(f->at[2], f->at[3], wall, light, glow);
    if (f->edge != EDGE_WALL) {
        line(between(f, 0.24f, 0), between(f, 0.24f, 0.78f), door, light, glow);
        line(between(f, 0.24f, 0.78f), between(f, 0.76f, 0.78f), door, light, glow);
        line(between(f, 0.76f, 0.78f), between(f, 0.76f, 0), door, light, glow);
    }
}

static void draw_thing(const Face *f, const ViewOptions *o, float light, float glow)
{
    Rect letter, halo;
    if (!gfx_letter_uv(f->ch, &letter, &halo)) {
        return;
    }
    const Color c = cell_color(o->palette, f->kind, f->color);
    Point at[4];
    for (int i = 0; i < 4; i++) {
        at[i] = seen(f->at[i]);
    }
    gfx_quad4(at, letter, shade(hot(c, glow, f->kind), light));
    if (glow <= 0.0f) {
        return;
    }
    /* The halo's picture is of a letter 8 wide and 16 high, with room around it. */
    const float w = f->at[2].x - f->at[0].x, x = f->at[0].x + w / 2,
                y = (f->at[0].y + f->at[1].y) / 2, z = -f->at[0].z;
    const float half_w = w / 8 * GLOW_CELL_W / 2, half_h = w / 8 * GLOW_CELL_H / 2;
    gfx_light((Rect){ x - half_w, y + half_h, x + half_w, y - half_h }, z, halo,
              shade(light_of(o->palette, f->kind, c), light * glow));
}

static void move_eye(const Map *m, bool jump)
{
    const float speed = jump ? 1.0f : GLIDE;
    if (m->hero_x >= 0) {
        eye_x += ((float)m->hero_x + 0.5f - eye_x) * speed;
        eye_y += ((float)m->hero_y + 0.5f - eye_y) * speed;
        angle += remainderf((float)m->heading * QUARTER - angle, 4 * QUARTER)
                 * speed; /* the short way around */
    }
    cosine = cosf(angle);
    sine = sinf(angle);
}

void top_draw_wire(const Map *m, const ViewOptions *o, float slider, bool jump)
{
    move_eye(m, jump);
    face_count = 0;
    const int at_x = (int)floorf(eye_x), at_y = (int)floorf(eye_y);
    for (int y = at_y - FAR_SQUARES; y <= at_y + FAR_SQUARES; y++) {
        for (int x = at_x - FAR_SQUARES; x <= at_x + FAR_SQUARES; x++) {
            if (map_has(m, x, y)) {
                look_around(m, x, y);
            }
        }
    }
    qsort(faces, (size_t)face_count, sizeof faces[0], farthest_first);
    const float glow = glow_of(o);
    for (const Face *f = faces; f < &faces[face_count]; f++) {
        const float squares = sqrtf(f->distance) / SQUARE,
                    light = 1.0f / (1.0f + 0.028f * squares * squares);
        (f->ch != 0 ? draw_thing : draw_wall)(f, o, light, glow);
    }
    gfx_draw_top_world(scene_background(o->palette), 0.0f, -FOCUS,
                       slider * EYES * (float)o->depth / DEPTH_DEFAULT);
}
