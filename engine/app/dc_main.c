/* Starts everything, draws every frame, and stops everything. */
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

#include "dc_app.h"
#include "dc_gfx.h"
#include "dc_later.h"
#include "dc_vault.h"

struct App app;
float slider(void) { return plat_slider(); }

void note(const char *format, ...)
{
    va_list args;
    FILE *f = later_open(run_path("log.txt"));
    if (f == NULL) {
        return;
    }
    va_start(args, format);
    vfprintf(f, format, args);
    va_end(args);
    fputc('\n', f);
    fclose(f);
}

/* ---- the top screen ---- */

PlayLook look_now(void)
{
    const ViewOptions *v = &settings.view;
    return (PlayLook){ .palette = v->palette,
                       .symbols = v->symbols,
                       .glow = glow_of(v),
                       .blink = app.frame / 20 % 3 != 2 };
}

void show_picture(const Picture *p)
{
    Map *m = &app.shown.map;
    int width = 1;
    for (int y = 0; y < p->rows; y++) {
        width = (int)strlen(p->row[y]) > width ? (int)strlen(p->row[y]) : width;
    }
    map_clear(m, width, p->rows);
    for (int y = 0; y < p->rows; y++) {
        for (int x = 0; p->row[y][x]; x++) {
            map_at(m, x, y)->ch = (uint8_t)(p->row[y][x] == ' ' ? 0 : p->row[y][x]);
        }
    }
    settings.view.center_x = p->center_x > 0 ? p->center_x : (float)width / 2;
    settings.view.center_y = p->center_y > 0 ? p->center_y : (float)p->rows / 2;
    app.top = TOP_PICTURE;
    app.jump = true;
}

void draw_top(void)
{
    ViewOptions view = settings.view;
    view.title = app.top == TOP_PICTURE;
    if (view.title) {
        view.zoom = ZOOM_COUNT - 1; /* a picture only fits the widest view */
    }
    if (app.top == TOP_GRAVE) {
        top_draw_grave(&app.game, &view, slider());
    } else if (dc_game.first_person && !view.title) {
        top_draw_wire(&app.shown.map, &view, slider(), app.jump);
    } else {
        top_draw_map(&app.shown.map, &view, slider(), app.jump);
    }
    app.jump = false;
}

/* ---- each frame ---- */

/* The buttons as lists see them: one axis at a time, and up and down repeat while held. */
static Input read_input(int ms)
{
    enum { WAIT_MS = 350, REPEAT_MS = 90 };
    static uint32_t axis, before;
    static int wait;
    const uint32_t upright = PAD_UP | PAD_DOWN;
    Input in = { .ms = ms };
    plat_input(&in.pad);
    in.held = pad_one_axis(&axis, in.pad.held, in.pad.x, in.pad.y);
    in.pressed =
        (in.pad.pressed & ~(uint32_t)PAD_DIRECTIONS) | (in.held & ~before & PAD_DIRECTIONS);
    if (in.held != before || (in.held & upright) == 0) {
        wait = WAIT_MS;
    } else {
        wait -= ms;
        if (wait <= 0) {
            in.pressed |= in.held & upright;
            wait = REPEAT_MS;
        }
    }
    before = in.held;
    return in;
}

static void frame(int ms)
{
    if (settings_take_failure()) {
        note("could not write settings");
    }
    const Input in = read_input(ms);
    look_again();
    app.page->step(&in);

    gfx_frame_begin();
    app.page->draw();
    gfx_frame_end();
    app.frame++;
}

static void read_card(void) /* only reading, which is quick on any card */
{
    settings_load();
    vault_load();
}

static void
make_folders(void) /* the first time that can take a minute; nobody has to wait for it */
{
    char path[64];
    const char *home = plat_home(), *slash = strrchr(home, '/');
    snprintf(path, sizeof path, "%.*s", slash != NULL ? (int)(slash - home) : 0, home);
    mkdir(path, 0777);
    mkdir(home, 0777);
}

static void run_app(void)
{
    uint64_t last = plat_ms();
    for (open_title(); plat_running();) {
        const uint64_t now = plat_ms();
        frame(now - last > 100 ? 100 : (int)(now - last));
        last = now;
    }
    if (run_state().running) { /* closed from the HOME Menu */
        run_hang_up();
        note("closing, game ended %d", run_wait_end(30000));
    }
}

int main(int argc, char **argv)
{
    plat_start(argc, argv);
    look_use(dc_game.look);
    later_start();
    gfx_start();
    show_picture(&dc_game.title_art);
    on_card(read_card);
    later_run(make_folders);
    later_fresh(run_path("log.txt"));
    note("%s %s", dc_game.id, BUILD_ID);

    run_app();
    later_stop();
    gfx_stop();
    plat_stop();
    return 0;
}
