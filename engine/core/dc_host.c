#define _GNU_SOURCE
#include "dc_host.h"

#include <errno.h>
#include <fcntl.h>
#include <setjmp.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#include "dc_terminal.h"

#define DC_HOST_ITSELF
#include "dc_rename.h"

static const DcHost *host;
static jmp_buf leave_game;
static int exit_status;
int dc_fixed; /* outside the game's own variables, so it lasts the whole game */

/* ---- the game's variables: see dc_mark.c ---- */

extern char dc_data_begin[], dc_data_end[], dc_bss_begin[], dc_bss_end[];
static char *first_data;

/* A save being written, or NULL. The game may close and reopen it by name; it's still this one. */
static FILE *save_out;
static int save_questions; /* asked while saving, when nobody can answer */
#define SAVE_HANDLE 30000  /* for games that make the file with open() first */

static bool is_save(const char *path)
{
    if (host->save_name == NULL || path == NULL) {
        return false;
    }
    const char *slash = strrchr(path, '/');
    return strcmp(path, host->save_name) == 0
           || (slash != NULL && strcmp(slash + 1, host->save_name) == 0);
}

static bool reset_variables(void)
{
    const size_t size = (size_t)(dc_data_end - dc_data_begin);
    if (first_data == NULL) {
        first_data = malloc(size);
        if (first_data == NULL) {
            return false;
        }
        memcpy(first_data, dc_data_begin, size);
    }
    memcpy(dc_data_begin, first_data, size);
    memset(dc_bss_begin, 0, (size_t)(dc_bss_end - dc_bss_begin));
    return true;
}

/* ---- memory and files the game leaves open when it exits ---- */

typedef union Block {
    struct {
        union Block *next;
        size_t size;
    } b;
    long long align[2];
} Block;
static Block *blocks;

#define FILES_MAX 24
static FILE *files[FILES_MAX];
static int handles[FILES_MAX], handle_count;

void *dc_calloc(size_t n, size_t size)
{
    if (size != 0 && n > (SIZE_MAX - sizeof(Block)) / size) {
        return NULL;
    }
    Block *b = calloc(1, sizeof *b + n * size);
    if (b == NULL) {
        return NULL;
    }
    b->b.next = blocks;
    b->b.size = n * size;
    blocks = b;
    return b + 1;
}

void *dc_malloc(size_t size) { return dc_calloc(1, size); }

void *dc_realloc(void *p, size_t size)
{
    void *new = dc_malloc(size);
    if (p != NULL && new != NULL) {
        const size_t old = ((Block *)p - 1)->b.size;
        memcpy(new, p, old < size ? old : size);
    }
    return new;
}

/*
 * Nothing is freed until the game ends. Old games go on using things they have freed, and what
 * happens then would depend on the system's allocator. This way every build does the same thing,
 * and the same seed gives the same game. They ask for far too little memory for this to matter.
 */
void dc_free(void *p) { (void)p; }

char *dc_strdup(const char *s)
{
    char *copy = dc_malloc(strlen(s) + 1);
    return copy != NULL ? strcpy(copy, s) : NULL;
}

static const char *real_name(const char *path)
{
    return host->file_from != NULL && strcmp(path, host->file_from) == 0 ? host->file_to : path;
}

static const HostFile *built_in(const char *path)
{
    const char *slash = strrchr(path, '/');
    const char *name = slash != NULL ? slash + 1 : path;
    const HostFile *f = host->files;
    if (f == NULL) {
        return NULL;
    }
    while (f->name != NULL && strcmp(f->name, name) != 0) {
        f++;
    }
    return f->name != NULL ? f : NULL;
}

FILE *dc_fopen(const char *path, const char *mode)
{
    if (path == NULL || mode == NULL) {
        return NULL;
    }
    if (is_save(path) && save_out != NULL) {
        if (mode[0] == 'w') {
            rewind(save_out);
        }
        return save_out;
    }
    if (is_save(path) && mode[0] != 'r') {
        return NULL; /* saving is only for host_save */
    }
    const HostFile *ours = mode[0] == 'r' && strchr(mode, '+') == NULL ? built_in(path) : NULL;
    FILE *f;
    if (is_save(path)) {
        f = host_saved();
    } else if (ours != NULL) {
        f = fmemopen((void *)ours->data, ours->size, "rb");
    } else {
        if (host->before_file != NULL) {
            host->before_file();
        }
        f = fopen(real_name(path), mode);
    }
    for (int i = 0; f != NULL && i < FILES_MAX; i++) {
        if (files[i] == NULL) {
            files[i] = f;
            break;
        }
    }
    return f;
}

int dc_fclose(FILE *f)
{
    if (f != NULL && f == save_out) {
        return fflush(f);
    }
    for (int i = 0; i < FILES_MAX; i++) {
        if (files[i] == f) {
            files[i] = NULL;
        }
    }
    return f != NULL ? fclose(f) : EOF;
}

int dc_open(const char *path, int flags, ...)
{
    mode_t mode = 0644;
    if (flags & O_CREAT) {
        va_list args;
        va_start(args, flags);
        mode = (mode_t)va_arg(args, int);
        va_end(args);
    }
    if (is_save(path)) {
        return save_out != NULL || (flags & (O_WRONLY | O_RDWR | O_CREAT)) == 0 ? SAVE_HANDLE : -1;
    }
    if (host->before_file != NULL) {
        host->before_file();
    }
    const int handle = open(real_name(path), flags, mode);
    if (handle >= 0 && handle_count < FILES_MAX) {
        handles[handle_count++] = handle;
    }
    return handle;
}

int dc_close(int handle)
{
    if (handle == SAVE_HANDLE) {
        return 0;
    }
    for (int i = 0; i < handle_count; i++) {
        if (handles[i] == handle) {
            handles[i--] = handles[--handle_count];
        }
    }
    return close(handle);
}

static void release_everything(void)
{
    while (blocks != NULL) {
        Block *next = blocks->b.next;
        free(blocks);
        blocks = next;
    }
    for (int i = 0; i < FILES_MAX; i++) {
        if (files[i] != NULL) {
            dc_fclose(files[i]);
        }
    }
    while (handle_count > 0) {
        close(handles[--handle_count]);
    }
}

FILE *host_saved(void)
{
    return host->saved != NULL ? fmemopen((void *)host->saved, host->saved_size, "rb") : NULL;
}

int dc_unlink(const char *path) { return is_save(path) ? 0 : unlink(real_name(path)); }

int dc_rename(const char *from, const char *to)
{
    return is_save(from) || is_save(to) ? 0 : rename(real_name(from), real_name(to));
}

int dc_access(const char *path, int mode)
{
    struct stat unused;
    (void)mode;
    return dc_stat(path, &unused);
}

int dc_stat(const char *path, struct stat *out)
{
    const HostFile *ours = built_in(path);
    if (ours == NULL && !is_save(path)) {
        return stat(real_name(path), out);
    }
    if (ours == NULL && host->saved == NULL) {
        errno = ENOENT;
        return -1;
    }
    memset(out, 0, sizeof *out);
    out->st_mode = S_IFREG | 0600;
    out->st_nlink = 1;
    out->st_size = (off_t)(ours != NULL ? ours->size : host->saved_size);
    return 0;
}

int dc_chmod(const char *path, mode_t mode)
{
    (void)path;
    (void)mode;
    return 0;
}
mode_t dc_umask(mode_t mask)
{
    (void)mask;
    return 0;
}

/* ---- starting and stopping ---- */

static uint32_t random_state;

int host_run(const DcHost *new_host, int (*program)(void))
{
    host = new_host;
    dc_fixed = host->fixes;
    exit_status = 1;
    random_state = 1;
    if (!reset_variables()) {
        return 1;
    }
    dc_term_reset();
    if (setjmp(leave_game) == 0) {
        exit_status = program();
    }
    release_everything();
    return exit_status;
}

bool host_save(bool (*write)(FILE *out), size_t spare, void **data, size_t *size)
{
    const size_t data_size = (size_t)(dc_data_end - dc_data_begin),
                 bss_size = (size_t)(dc_bss_end - dc_bss_begin);
    jmp_buf leave_later;
    char *bytes = NULL, *variables = malloc(data_size + bss_size);
    size_t length = 0;
    const int status = exit_status;
    volatile bool good = false;
    void *volatile screen = NULL;
    *data = NULL;
    *size = 0;
    save_out = variables != NULL ? open_memstream(&bytes, &length) : NULL;
    if (save_out != NULL && (screen = dc_term_keep()) != NULL) {
        memcpy(variables, dc_data_begin, data_size);
        memcpy(variables + data_size, dc_bss_begin, bss_size);
        memcpy(leave_later, leave_game, sizeof leave_game);
        save_questions = 0;
        if (setjmp(leave_game) == 0) {
            good = write(save_out);
        } else {
            good = exit_status == 0; /* it saved and expected to exit */
        }
        memcpy(leave_game, leave_later, sizeof leave_game);
        memcpy(dc_data_begin, variables, data_size);
        memcpy(dc_bss_begin, variables + data_size, bss_size);
        dc_term_put_back(screen);
        exit_status = status;
        good = good && !ferror(save_out);
        for (size_t i = 0; i < spare; i++) {
            fputc(0, save_out);
        }
    }
    if (save_out != NULL) {
        good = fclose(save_out) == 0 && good && length > spare;
    }
    save_out = NULL;
    free(variables);
    if (!good) {
        free(bytes);
        return false;
    }
    *data = bytes;
    *size = length - spare;
    return true;
}

void host_exit(int status)
{
    exit_status = status;
    longjmp(leave_game, 1);
}

void dc_exit(int status) { host_exit(status); }
void dc_abort(void) { host_exit(1); }

/* ---- keys and the screen ---- */

int host_key(void)
{
    if (save_out == NULL) {
        return host->next_key();
    }
    if (++save_questions > 50) {
        host_exit(1);
    }
    return KEY_ESCAPE;
}

void host_show(void)
{
    if (save_out == NULL && host->show != NULL) {
        host->show();
    }
}

void host_pause(int ms)
{
    if (save_out == NULL && host->pause != NULL) {
        host->pause(ms);
    }
}

int32_t host_seed(void) { return host->seed; }
const char *host_name(void) { return host->name; }

void dc_term_on_refresh(void) { host_show(); }
int dc_term_read_key(void) { return host_key(); }

int dc_term_read_line(char *out, int max)
{
    int n = 0, key;
    while ((key = host_key()) != '\n' && key != '\r') {
        if (key == '\b' || key == 127) {
            n -= n > 0;
        } else if (n < max - 1 && key > 0 && key < 256) {
            out[n++] = (char)key;
        }
    }
    if (max > 0) {
        out[n] = '\0';
    }
    return 0;
}

char *dc_fgets(char *out, int size, FILE *f)
{
    if (f != stdin) {
        return fgets(out, size, f);
    }
    dc_term_read_line(out, size);
    return out;
}

int dc_getchar(void) { return host_key(); }

/* ---- output outside the screen ---- */

void host_say(const char *s)
{
    if (save_out == NULL && host->text != NULL) {
        host->text(s);
    }
}

int dc_vfprintf(FILE *f, const char *format, va_list args)
{
    char text[2048];
    if (f != stdout && f != stderr) {
        return vfprintf(f, format, args);
    }
    const int n = vsnprintf(text, sizeof text, format, args);
    host_say(text);
    return n;
}

int dc_vprintf(const char *format, va_list args) { return dc_vfprintf(stdout, format, args); }

int dc_printf(const char *format, ...)
{
    va_list args;
    va_start(args, format);
    const int n = dc_vfprintf(stdout, format, args);
    va_end(args);
    return n;
}

int dc_fprintf(FILE *f, const char *format, ...)
{
    va_list args;
    va_start(args, format);
    const int n = dc_vfprintf(f, format, args);
    va_end(args);
    return n;
}

int dc_puts(const char *s)
{
    host_say(s);
    host_say("\n");
    return 0;
}

int dc_putchar(int c)
{
    const char text[2] = { (char)c, '\0' };
    if (c != '\a') {
        host_say(text);
    }
    return c;
}

int dc_fputs(const char *s, FILE *f)
{
    if (f != stdout && f != stderr) {
        return fputs(s, f);
    }
    host_say(s);
    return 0;
}

/* Old games write their saves a byte at a time, and only one thread uses a game's files: no lock
 * for each. */
int dc_fputc(int c, FILE *f)
{
    return f == stdout || f == stderr ? dc_putchar(c) : putc_unlocked(c, f);
}
int dc_fflush(FILE *f) { return f == stdout || f == stderr ? 0 : fflush(f); }
void dc_perror(const char *s) { dc_printf("%s could not be opened\n", s); }

/* ---- the system, as the game sees it ---- */

/* One time for the whole game, from its seed. */
time_t dc_time(time_t *out)
{
    const time_t now = host->seed;
    if (out != NULL) {
        *out = now;
    }
    return now;
}

struct tm *dc_localtime(const time_t *t) { return gmtime(t); }
char *dc_ctime(const time_t *t) { return asctime(gmtime(t)); }

/* C libraries' random numbers differ, so games that use its generator get this one. */
int dc_rand(void)
{
    random_state = random_state * 1103515245u + 12345u;
    return (int)(random_state >> 16 & 0x7fff);
}

void dc_srand(unsigned seed) { random_state = seed; }
long dc_random(void) { return (long)dc_rand() << 15 | dc_rand(); }

char *dc_getenv(const char *name)
{
    return host->options_name != NULL && strcmp(name, host->options_name) == 0
               ? (char *)host->options
               : NULL;
}

int dc_getpid(void) { return 0; }
int dc_id(void) { return 1; }
int dc_set_id(int id)
{
    (void)id;
    return 0;
}
unsigned dc_sleep(unsigned seconds)
{
    host_pause((int)seconds * 1000);
    return 0;
}
int dc_usleep(unsigned long us)
{
    host_pause((int)(us / 1000));
    return 0;
}
DcSignal dc_signal(int number, DcSignal handler)
{
    (void)number;
    (void)handler;
    return NULL;
}
int dc_nothing(void) { return 0; }
