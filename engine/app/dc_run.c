#include "dc_run.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "dc_from_term.h"
#include "dc_later.h"
#include "dc_plat.h"
#include "dc_terminal.h"
#include "dc_vault.h"

#define STACK_BYTES (160 * 1024)
#define SHOW_MS 14     /* one refresh of the screen, so that what flies can be seen */
#define RUN_STEP_MS 33 /* two, for each step of a run after the first */

static PlatThread *thread;

static View work;  /* the game's thread fills it in, */
static View shown; /* and this is the copy for the others */
static bool waiting, running, save_failed, hang_up, snapshot;
static unsigned version;
static int given;
static float save_ms;

static DcHost host;
static NewGame playing;
static DcStart start_kind;
static bool saved_this_run;

static char text[6000];

const char *run_path(const char *name)
{
    static char path[4][160];
    static int at;
    at = (at + 1) % 4;
    snprintf(path[at], sizeof path[at], "%s/%s", plat_home(), name);
    return path[at];
}

static void publish(bool asking)
{
    /* The map stays from one time to the next; everything else starts empty. */
    memset(&work, 0, offsetof(View, map));
    work.asking = asking;
    dc_game.look_at(&work);
    plat_lock(LOCK_GAME);
    view_copy(&shown, &work);
    waiting = asking;
    version++;
    plat_unlock(LOCK_GAME);
}

static int steps; /* since the last key */

static void on_show(void)
{
    const int x = work.map.hero_x, y = work.map.hero_y;
    publish(false);
    steps += work.map.hero_x != x || work.map.hero_y != y;
    plat_sleep(steps > 1 ? RUN_STEP_MS : SHOW_MS);
}

static void on_text(const char *s)
{
    const size_t n = strlen(text);
    snprintf(text + n, sizeof text - n, "%s", s);
}

/* ---- saving ---- */

/* Into memory, which takes milliseconds; the card gets it in the background. */
static bool save_now(void)
{
    void *data;
    size_t size;
    const double began = plat_ms_exact();
    bool good = dc_game.save != NULL && host_save(dc_game.save, DC_SAVE_TRAILER, &data, &size);
    good = good && vault_put(data, size, playing.fixes);
    save_ms = (float)(plat_ms_exact() - began);
    return good;
}

/* ---- keys ---- */

static int next_player_key(void)
{
    publish(true);
    steps = 0;
    for (;;) {
        plat_lock(LOCK_GAME);
        const bool ready = hang_up || !waiting;
        const bool save = snapshot && !ready;
        const int key = hang_up ? KEY_HANGUP : given;
        snapshot = snapshot && !save;
        if (ready) {
            waiting = false;
        }
        plat_unlock(LOCK_GAME);
        if (save) {
            save_now();
        } else if (ready) {
            return key;
        } else {
            plat_wait(EVENT_KEY, -1);
        }
    }
}

static int on_key(void)
{
    for (;;) {
        const int key = next_player_key();
        if (key >= 0) {
            return key;
        }
        const bool saved = save_now();
        plat_lock(LOCK_GAME);
        save_failed = !saved;
        saved_this_run |= saved;
        plat_unlock(LOCK_GAME);
        if (saved || key == KEY_HANGUP) {
            host_exit(saved ? 0 : 1);
        }
    }
}

static void on_pause(int ms)
{
    plat_sleep(ms);
}

/* ---- running ---- */

static int program(void)
{
    if (dc_game.rows > 0) {
        dc_term_configure(dc_game.rows, dc_game.cols);
    }
    map_clear(&work.map, 1, 1);
    return dc_game.run(start_kind);
}

static void play_game(void)
{
    const int code = host_run(&host, program);
    if (code == 0 && !hang_up && !saved_this_run && start_kind != START_SCORES) {
        vault_drop();
    }
}

static void game_main(void *unused)
{
    (void)unused;
    play_game();
    plat_lock(LOCK_GAME);
    waiting = false;
    running = false;
    version++;
    plat_unlock(LOCK_GAME);
}

static void launch(void)
{
    static char score_place[160];
    plat_unsignal(EVENT_KEY);
    run_wait_end(-1);
    text[0] = '\0';
    hang_up = waiting = saved_this_run = save_failed = snapshot = false;
    running = true;
    map_clear(&work.map, 1, 1);
    memset(&work, 0, offsetof(View, map));
    work.ask = ASK_KEY;
    view_copy(&shown, &work);
    version++;
    host = (DcHost){ .next_key = on_key,
                     .show = on_show,
                     .text = on_text,
                     .pause = on_pause,
                     .name = playing.name,
                     .options = playing.options[0] ? playing.options : NULL,
                     .options_name = dc_game.options_name,
                     .seed = playing.seed,
                     .fixes = playing.fixes,
                     .save_name = dc_game.save_file,
                     .files = dc_game.files };
    if (dc_game.score_file[0] != NULL) {
        const char *own = dc_game.score_file[playing.fixes != 0 && dc_game.score_file[1] != NULL];
        snprintf(score_place, sizeof score_place, "%s", run_path(own));
        host.file_from = dc_game.score_file[0];
        host.file_to = score_place;
    }
    if (start_kind == START_RESTORE) {
        host.saved = vault_data(&host.saved_size);
    }
    /* Below the drawing thread, on the same core: the game works in the time left in each frame. */
    thread = plat_thread(game_main, NULL, STACK_BYTES, 1);
    if (thread == NULL) {
        running = false;
    }
}

void run_start(DcStart start, const NewGame *g)
{
    start_kind = start;
    playing = *g;
    if (start == START_NEW) {
        vault_drop();
    }
    launch();
}

RunState run_state(void)
{
    plat_lock(LOCK_GAME);
    const RunState now = { waiting, running, save_failed, version };
    plat_unlock(LOCK_GAME);
    return now;
}

void run_look(View *out)
{
    plat_lock(LOCK_GAME);
    view_copy(out, &shown);
    plat_unlock(LOCK_GAME);
}

bool run_idle(void)
{
    plat_lock(LOCK_GAME);
    const bool idle = (waiting && !snapshot) || !running;
    plat_unlock(LOCK_GAME);
    return idle;
}

void run_send(int key)
{
    plat_lock(LOCK_GAME);
    const bool wanted = waiting;
    given = key;
    waiting = false;
    if (key == KEY_SAVE) {
        save_failed = false;
    }
    if (key == KEY_HANGUP) {
        hang_up = true;
    }
    plat_unlock(LOCK_GAME);
    if (wanted) {
        plat_signal(EVENT_KEY);
    }
}

void run_hang_up(void)
{
    plat_lock(LOCK_GAME);
    hang_up = true;
    plat_unlock(LOCK_GAME);
    plat_signal(EVENT_KEY);
}

void run_snapshot(void)
{
    if (dc_game.save == NULL) {
        return;
    }
    plat_lock(LOCK_GAME);
    snapshot = running;
    plat_unlock(LOCK_GAME);
    plat_signal(EVENT_KEY);
}

bool run_wait_end(int ms)
{
    if (thread == NULL) {
        return true;
    }
    if (!plat_join(thread, ms)) {
        return false;
    }
    thread = NULL;
    return true;
}

float run_save_ms(void) { return save_ms; }
const char *run_text(void) { return text; }
