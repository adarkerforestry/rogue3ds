/* What the app needs from the machine it runs on. */
#ifndef DC_PLAT_H
#define DC_PLAT_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifndef DC_SUFFIX /* of the card folder: the build for development has its own */
#define DC_SUFFIX ""
#endif

void plat_start(int argc, char **argv); /* before anything else */
void plat_stop(void);
bool plat_running(void); /* once a frame; false when the program has to close */

uint64_t plat_ms(void);     /* a clock that only goes on */
double plat_ms_exact(void); /* for measuring */
int64_t plat_date(void);    /* seconds since 1970 */
void plat_sleep(int ms);

typedef struct {
    uint32_t pressed, held; /* PAD_ bits; directions come from the Circle Pad as well */
    int x, y;               /* the Circle Pad's */
    bool stick;             /* it is the Circle Pad that is pushed sideways */
    bool touch;             /* a new one, */
    int touch_x, touch_y;   /* and where */
} PlatInput;
void plat_input(PlatInput *out);
float plat_slider(void);

/* The system's keyboard. False when the player took it back. */
bool plat_ask_text(const char *hint, const char *start, bool number, char *out, size_t size);

/* The game's folder on the card, without a slash at the end. */
const char *plat_home(void);

typedef struct PlatThread PlatThread;
/* `below` the main thread by so many steps; lower ones only run while the others wait. NULL when
 * there is none. */
PlatThread *plat_thread(void (*run)(void *), void *argument, int stack, int below);
bool plat_join(PlatThread *t,
               int ms); /* true once it has ended, and then it is gone; -1 waits for ever */

enum { LOCK_GAME, LOCK_LATER, LOCK_COUNT };
void plat_lock(int lock);
void plat_unlock(int lock);
enum { EVENT_KEY, EVENT_LATER, EVENT_COUNT };
void plat_signal(int event);
void plat_wait(int event, int ms); /* until it is signaled, which uses it up; -1 waits for ever */
void plat_unsignal(int event);

#endif
