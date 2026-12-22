/*
 * Included ahead of every file of the game by the compiler (-include), so the files themselves stay
 * untouched. Calls that would end the program, reach the system or outlive a game go to dc_host.c.
 */
#ifndef DC_RENAME_H
#define DC_RENAME_H

#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <time.h>
#include <unistd.h>

extern int dc_fixed; /* a game's rules.py: which set of fixes this game is played with, or 0 */

void dc_exit(int status) __attribute__((noreturn));
void dc_abort(void) __attribute__((noreturn));
int dc_printf(const char *format, ...);
int dc_fprintf(FILE *f, const char *format, ...);
int dc_vprintf(const char *format, va_list args);
int dc_vfprintf(FILE *f, const char *format, va_list args);
int dc_puts(const char *s);
int dc_putchar(int c);
int dc_fputs(const char *s, FILE *f);
int dc_fputc(int c, FILE *f);
int dc_fflush(FILE *f);
void dc_perror(const char *s);
char *dc_fgets(char *out, int size, FILE *f);
int dc_getchar(void);
FILE *dc_fopen(const char *path, const char *mode);
int dc_fclose(FILE *f);
int dc_open(const char *path, int flags, ...);
int dc_close(int handle);
int dc_unlink(const char *path);
int dc_rename(const char *from, const char *to);
int dc_stat(const char *path, struct stat *out);
int dc_access(const char *path, int mode);
int dc_chmod(const char *path, mode_t mode);
mode_t dc_umask(mode_t mask);
void *dc_malloc(size_t size);
void *dc_calloc(size_t n, size_t size);
void *dc_realloc(void *p, size_t size);
void dc_free(void *p);
char *dc_strdup(const char *s);
time_t dc_time(time_t *out);
struct tm *dc_localtime(const time_t *t);
char *dc_ctime(const time_t *t);
int dc_rand(void);
void dc_srand(unsigned seed);
long dc_random(void);
char *dc_getenv(const char *name);
int dc_getpid(void);
int dc_id(void);
int dc_set_id(int id);
unsigned dc_sleep(unsigned seconds);
int dc_usleep(unsigned long us);
typedef void (*DcSignal)(int);
DcSignal dc_signal(int number, DcSignal handler);
int dc_nothing(void);

#ifndef DC_HOST_ITSELF
#undef putchar
#undef getchar
#undef putc
#undef fputc
#define exit dc_exit
#define _exit dc_exit
#define abort dc_abort
#define printf dc_printf
#define fprintf dc_fprintf
#define vprintf dc_vprintf
#define vfprintf dc_vfprintf
#define puts dc_puts
#define putchar dc_putchar
#define fputs dc_fputs
#define fputc dc_fputc
#define putc dc_fputc
#define fflush dc_fflush
#define perror dc_perror
#define fgets dc_fgets
#define getchar dc_getchar
#define fopen dc_fopen
#define fclose dc_fclose
#define open dc_open
#define close dc_close
#define unlink dc_unlink
#define remove dc_unlink
#define rename dc_rename
#define stat(path, out) dc_stat(path, out) /* leave struct stat alone */
#define access dc_access
#define chmod dc_chmod
#define umask dc_umask
#define malloc dc_malloc
#define calloc dc_calloc
#define realloc dc_realloc
#define free dc_free
#define strdup dc_strdup
#define time dc_time
#define localtime dc_localtime
#define ctime dc_ctime
#define rand dc_rand
#define srand dc_srand
#define random dc_random
#define srandom dc_srand
#define getenv dc_getenv
#define getpid dc_getpid
#define getuid dc_id
#define geteuid dc_id
#define getgid dc_id
#define getegid dc_id
#define setuid dc_set_id
#define setgid dc_set_id
#define sleep dc_sleep
#define usleep dc_usleep
#define signal dc_signal
#define ioctl(...) dc_nothing()
#define kill(...) dc_nothing()
#define alarm(...) dc_nothing()
#define system(...) dc_nothing()
#define flock(...) dc_nothing()
#define link(...) (-1)
#endif

#endif
