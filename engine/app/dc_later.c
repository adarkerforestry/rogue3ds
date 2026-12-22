#define _GNU_SOURCE
#include "dc_later.h"

#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "dc_plat.h"

#define STACK_BYTES (32 * 1024)
#define ROUND_MS 3000 /* small additions wait this long for company */
#define PATH_MAX_LENGTH 120

typedef enum { ADD, FRESH, REPLACE, REMOVE, RUN } What;

typedef struct Job {
    struct Job *next;
    What what;
    char path[PATH_MAX_LENGTH];
    char *data;
    size_t used, room;
    LaterDone done;
    void (*work)(void);
} Job;

static Job *first, *last;
static PlatThread *thread;
static bool busy, stopping;
static char given_up[PATH_MAX_LENGTH]; /* a file that refused an addition */

static bool put_in(What what, const char *path, void *data, size_t size, LaterDone done,
                   void (*work)(void))
{
    Job *j = calloc(1, sizeof *j);
    if (j == NULL) {
        free(data);
        return false;
    }
    j->what = what;
    snprintf(j->path, sizeof j->path, "%s", path);
    j->data = data;
    j->used = j->room = size;
    j->done = done;
    j->work = work;
    plat_lock(LOCK_LATER);
    if (last != NULL) {
        last->next = j;
    } else {
        first = j;
    }
    last = j;
    plat_unlock(LOCK_LATER);
    if (what != ADD) {
        plat_signal(EVENT_LATER);
    }
    return true;
}

/* ---- additions ---- */

static bool add(const char *path, const char *data, size_t n)
{
    bool added = false;
    plat_lock(LOCK_LATER);
    if (last != NULL && last->what == ADD && strcmp(last->path, path) == 0) {
        if (last->used + n > last->room) {
            const size_t room = (last->used + n) * 2 + 512;
            char *more = realloc(last->data, room);
            if (more != NULL) {
                last->data = more;
                last->room = room;
            }
        }
        if (last->used + n <= last->room) {
            memcpy(last->data + last->used, data, n);
            last->used += n;
            added = true;
        }
    }
    plat_unlock(LOCK_LATER);
    if (added) {
        return true;
    }
    char *copy = malloc(n);
    if (copy != NULL) {
        memcpy(copy, data, n);
    }
    return copy != NULL && put_in(ADD, path, copy, n, NULL, NULL);
}

#ifdef _READ_WRITE_BUFSIZE_TYPE
typedef int Kept; /* what funopen wants differs from one C library to the next */
typedef _READ_WRITE_BUFSIZE_TYPE Size;
#else
typedef ssize_t Kept;
typedef size_t Size;
#endif

static Kept keep(void *cookie, const char *data, Size n)
{
    return add(cookie, data, (size_t)n) ? (Kept)n : -1;
}

static int forget(void *cookie)
{
    free(cookie);
    return 0;
}

FILE *later_open(const char *path)
{
    char *name = strdup(path);
#ifdef __linux__
    FILE *out =
        name != NULL
            ? fopencookie(name, "w", (cookie_io_functions_t){ .write = keep, .close = forget })
            : NULL;
#else
    FILE *out = name != NULL ? funopen(name, NULL, keep, NULL, forget) : NULL;
#endif
    if (out != NULL) {
        setvbuf(out, NULL, _IOLBF, 256); /* whole lines, so a crash never leaves half of one */
    } else {
        free(name);
    }
    return out;
}

void later_fresh(const char *path) { put_in(FRESH, path, NULL, 0, NULL, NULL); }

bool later_replace(const char *path, void *data, size_t size, LaterDone done)
{
    return put_in(REPLACE, path, data, size, done, NULL);
}

void later_remove(const char *path, LaterDone done)
{
    if (!put_in(REMOVE, path, NULL, 0, done, NULL) && done != NULL) {
        done(false);
    }
}

bool later_run(void (*work)(void)) { return put_in(RUN, "", NULL, 0, NULL, work); }

/* ---- on the writing thread ---- */

static bool other_name(const char *path, const char *end, char out[PATH_MAX_LENGTH + 8])
{
    return snprintf(out, PATH_MAX_LENGTH + 8, "%s%s", path, end) < PATH_MAX_LENGTH + 8;
}

static bool gone(const char *path) { return unlink(path) == 0 || errno == ENOENT; }

static bool write_file(const char *path, const char *mode, const char *data, size_t size)
{
    FILE *f = fopen(path, mode);
    if (f == NULL) {
        return false;
    }
    setvbuf(f, NULL, _IONBF,
            0); /* it is all here: one large write is many times faster than small ones */
    const bool good = size == 0 || fwrite(data, 1, size, f) == size;
    return fclose(f) == 0 && good;
}

/* The card can't replace a file in one step, so for a moment only the backup is there. */
static bool replace(const char *path, const char *data, size_t size)
{
    char temp[PATH_MAX_LENGTH + 8], backup[PATH_MAX_LENGTH + 8];
    struct stat st;
    if (!other_name(path, ".tmp", temp) || !other_name(path, ".bak", backup)) {
        return false;
    }
    if (!write_file(temp, "wb", data, size)) {
        unlink(temp);
        return false;
    }
    if (stat(path, &st) != 0) {
        return errno == ENOENT && rename(temp, path) == 0 && gone(backup);
    }
    if (!S_ISREG(st.st_mode) || !gone(backup) || rename(path, backup) != 0) {
        return false;
    }
    if (rename(temp, path) == 0) {
        unlink(backup);
        return true;
    }
    rename(backup, path);
    return false;
}

static void do_job(Job *j)
{
    char backup[PATH_MAX_LENGTH + 8];
    bool good = true;
    switch (j->what) {
    case ADD:
        if (strcmp(j->path, given_up) != 0 && !write_file(j->path, "ab", j->data, j->used)) {
            snprintf(given_up, sizeof given_up, "%s", j->path);
        }
        break;
    case FRESH:
        if (strcmp(j->path, given_up) == 0) {
            given_up[0] = '\0';
        }
        if (!write_file(j->path, "wb", "", 0)) {
            snprintf(given_up, sizeof given_up, "%s", j->path);
        }
        break;
    case REPLACE: good = replace(j->path, j->data, j->used); break;
    case REMOVE: good = other_name(j->path, ".bak", backup) && gone(backup) && gone(j->path); break;
    case RUN: j->work();
    }
    if (j->done != NULL) {
        j->done(good);
    }
}

static bool work_through(void)
{
    plat_lock(LOCK_LATER);
    Job *j = first;
    if (j != NULL) {
        first = j->next;
        if (first == NULL) {
            last = NULL;
        }
    } else {
        busy = false;
    }
    plat_unlock(LOCK_LATER);
    if (j == NULL) {
        return false;
    }
    do_job(j);
    free(j->data);
    free(j);
    return true;
}

static void writer(void *unused)
{
    (void)unused;
    for (;;) {
        plat_lock(LOCK_LATER);
        busy = true;
        const bool leaving = stopping;
        plat_unlock(LOCK_LATER);
        while (work_through())
            ;
        if (leaving) {
            return;
        }
        plat_wait(EVENT_LATER, ROUND_MS);
    }
}

void later_start(void)
{
    /* Lower priority than the game too: it's not urgent. */
    thread = plat_thread(writer, NULL, STACK_BYTES, 2);
}

bool later_idle(void)
{
    plat_lock(LOCK_LATER);
    const bool idle = first == NULL && !busy;
    plat_unlock(LOCK_LATER);
    return idle;
}

void later_wait(void)
{
    if (thread == NULL) { /* there was no thread to be had: do its work here */
        while (work_through())
            ;
        return;
    }
    while (!later_idle()) {
        plat_signal(EVENT_LATER);
        plat_sleep(2);
    }
}

void later_stop(void)
{
    if (thread == NULL) {
        later_wait();
        return;
    }
    plat_lock(LOCK_LATER);
    stopping = true;
    plat_unlock(LOCK_LATER);
    plat_signal(EVENT_LATER);
    plat_join(thread, -1);
    thread = NULL;
    stopping = false;
}

static void *read_file(const char *path, size_t *size)
{
    struct stat st;
    if (stat(path, &st) != 0 || !S_ISREG(st.st_mode) || st.st_size <= 0
        || st.st_size > 16 * 1024 * 1024) {
        return NULL;
    }
    FILE *f = fopen(path, "rb");
    void *data = f != NULL ? malloc((size_t)st.st_size) : NULL;
    if (f != NULL) {
        setvbuf(f, NULL, _IONBF, 0);
    }
    const bool good = data != NULL && fread(data, 1, (size_t)st.st_size, f) == (size_t)st.st_size;
    if (f != NULL) {
        fclose(f);
    }
    if (!good) {
        free(data);
        return NULL;
    }
    *size = (size_t)st.st_size;
    return data;
}

void *later_read(const char *path, size_t *size)
{
    char backup[PATH_MAX_LENGTH + 8];
    void *data = read_file(path, size);
    return data != NULL || !other_name(path, ".bak", backup) ? data : read_file(backup, size);
}
