#include "dc_plat.h"

#include <3ds.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "dc_game.h"
#include "dc_pad.h"

static LightLock locks[LOCK_COUNT];
static LightEvent events[EVENT_COUNT];
static bool speedup = true;

/* The system goes back to the slow clock whenever the program was away. */
static void on_apt(APT_HookType event, void *unused)
{
    (void)unused;
    if (event == APTHOOK_ONRESTORE || event == APTHOOK_ONWAKEUP) {
        osSetSpeedupEnable(speedup);
    }
}

void plat_start(int argc, char **argv)
{
    static aptHookCookie cookie;
    (void)argc;
    (void)argv;
    osSetSpeedupEnable(true); /* New 3DS only; does nothing on others */
    aptHook(&cookie, on_apt, NULL);
    for (int i = 0; i < LOCK_COUNT; i++) {
        LightLock_Init(&locks[i]);
    }
    for (int i = 0; i < EVENT_COUNT; i++) {
        LightEvent_Init(&events[i], RESET_ONESHOT);
    }
}

void plat_stop(void) {}
bool plat_running(void) { return aptMainLoop(); }

uint64_t plat_ms(void) { return osGetTime(); }

double plat_ms_exact(void) { return (double)svcGetSystemTick() / CPU_TICKS_PER_MSEC; }

int64_t plat_date(void) { return time(NULL); }
void plat_sleep(int ms) { svcSleepThread(ms * 1000000LL); }

/* ---- input ---- */

static uint32_t pad_bits(u32 keys)
{
    static const struct {
        u32 theirs;
        uint32_t ours;
    } bits[] = {
        { KEY_UP, PAD_UP },       { KEY_DOWN, PAD_DOWN },   { KEY_LEFT, PAD_LEFT },
        { KEY_RIGHT, PAD_RIGHT }, { KEY_A, PAD_A },         { KEY_B, PAD_B },
        { KEY_X, PAD_X },         { KEY_Y, PAD_Y },         { KEY_L, PAD_L },
        { KEY_R, PAD_R },         { KEY_START, PAD_START },
    };
    uint32_t out = 0;
    for (size_t i = 0; i < sizeof bits / sizeof *bits; i++) {
        if (keys & bits[i].theirs) { /* KEY_UP and the like include the Circle Pad */
            out |= bits[i].ours;
        }
    }
    return out;
}

void plat_input(PlatInput *out)
{
    circlePosition at;
    touchPosition touch;
    hidScanInput();
    hidCircleRead(&at);
    hidTouchRead(&touch);
    *out = (PlatInput){ pad_bits(hidKeysDown()),
                        pad_bits(hidKeysHeld()),
                        at.dx,
                        at.dy,
                        (hidKeysHeld() & (KEY_CPAD_LEFT | KEY_CPAD_RIGHT)) != 0,
                        (hidKeysDown() & KEY_TOUCH) != 0,
                        touch.px,
                        touch.py };
}

float plat_slider(void) { return osGet3DSliderState(); }

bool plat_ask_text(const char *hint, const char *start, bool number, char *out, size_t size)
{
    char typed[80];
    SwkbdState keyboard;
    if (size > sizeof typed) {
        size = sizeof typed;
    }
    swkbdInit(&keyboard, number ? SWKBD_TYPE_NUMPAD : SWKBD_TYPE_WESTERN, 2, (int)size - 1);
    swkbdSetHintText(&keyboard, hint);
    swkbdSetInitialText(&keyboard, start);
    swkbdSetValidation(&keyboard, SWKBD_NOTEMPTY_NOTBLANK, 0, 0);
    if (swkbdInputText(&keyboard, typed, sizeof typed) != SWKBD_BUTTON_CONFIRM) {
        return false;
    }
    for (char *c = typed; *c; c++) { /* old games know plain ASCII only */
        if (*c < ' ' || *c > '~') {
            *c = '?';
        }
    }
    snprintf(out, size, "%s", typed);
    return true;
}

const char *plat_home(void)
{
    static char home[64];
    if (home[0] == '\0') {
        snprintf(home, sizeof home, "sdmc:/3ds/%s" DC_SUFFIX, dc_game.id);
    }
    return home;
}

/* ---- threads ---- */

struct PlatThread {
    Thread thread;
    void (*run)(void *);
    void *argument;
};

static void begin(void *t) { ((PlatThread *)t)->run(((PlatThread *)t)->argument); }

PlatThread *plat_thread(void (*run)(void *), void *argument, int stack, int below)
{
    static s32 priority; /* the first caller's, which is the one that draws */
    PlatThread *t = malloc(sizeof *t);
    if (t == NULL) {
        return NULL;
    }
    if (priority == 0) {
        svcGetThreadPriority(&priority, CUR_THREAD_HANDLE);
    }
    *t = (PlatThread){ .run = run, .argument = argument };
    t->thread = threadCreate(begin, t, (size_t)stack, priority + below, 0, false);
    if (t->thread == NULL) {
        free(t);
        return NULL;
    }
    return t;
}

bool plat_join(PlatThread *t, int ms)
{
    if (threadJoin(t->thread, ms < 0 ? U64_MAX : (u64)ms * 1000000)
        != 0) { /* out of time is a positive result */
        return false;
    }
    threadFree(t->thread);
    free(t);
    return true;
}

void plat_lock(int lock) { LightLock_Lock(&locks[lock]); }
void plat_unlock(int lock) { LightLock_Unlock(&locks[lock]); }
void plat_signal(int event) { LightEvent_Signal(&events[event]); }
void plat_unsignal(int event) { LightEvent_Clear(&events[event]); }

void plat_wait(int event, int ms)
{
    if (ms < 0) {
        LightEvent_Wait(&events[event]);
    } else {
        LightEvent_WaitTimeout(&events[event], ms * 1000000LL);
    }
}

