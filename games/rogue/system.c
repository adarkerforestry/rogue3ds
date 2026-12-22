/* What Rogue's mdport.c does on a computer. Most of it means nothing here. */
#include <stdbool.h>
#include <stdlib.h>

#include "curses.h"
#include "dc_host.h"

/* Rogue has its own, untyped declarations of all of these. */
int md_readchar(void);
int md_getuid(void), md_getpid(void);
char *md_getusername(void), *md_getrealname(int uid), *md_gethomedir(void),
    *md_getpass(char *prompt);
char *md_crypt(char *key, char *salt);
int md_unlink(char *file), md_unlink_open_file(char *file, FILE *f), md_chmod(char *file, int mode);
int md_shellescape(void), md_hasclreol(void), md_erasechar(void), md_killchar(void);
int md_dsuspchar(void), md_setdsuspchar(int c), md_suspchar(void), md_setsuspchar(int c);
void md_sleep(int seconds), md_init(void), md_normaluser(void), md_raw_standout(void),
    md_raw_standend(void);
void md_tstpsignal(void), md_tstphold(void), md_tstpresume(void), md_ignoreallsignals(void);
void md_onsignal_autosave(void), md_onsignal_exit(void), md_onsignal_default(void);
int dc_unlink(const char *path);
int dc_fclose(FILE *f);

int md_readchar(void) { return getch(); }

int md_getuid(void) { return 1; }
int md_getpid(void) { return 0; } /* Rogue adds it to the time for its seed */
char *md_getusername(void) { return (char *)(uintptr_t)host_name(); }
char *md_getrealname(int uid) { return uid >= 0 ? md_getusername() : NULL; }

static char nothing[] = "";
char *md_gethomedir(void) { return nothing; }
char *md_getpass(char *prompt) { return prompt != NULL ? nothing : NULL; }
char *md_crypt(char *key, char *salt) { return salt != NULL ? key : NULL; }

int md_unlink(char *file) { return dc_unlink(file); }
int md_chmod(char *file, int mode) { return file != NULL && mode >= 0 ? 0 : -1; }

/* Unix can delete a file that is still open. The 3DS can't, and Rogue is done reading by now. */
int md_unlink_open_file(char *file, FILE *f)
{
    if (f != NULL) {
        dc_fclose(f);
    }
    return dc_unlink(file);
}

int md_shellescape(void) { return 0; }
int md_hasclreol(void) { return 1; } /* picks full-page lists, as on any modern terminal */
int md_erasechar(void) { return '\b'; }
int md_killchar(void) { return 21; }
int md_dsuspchar(void) { return 0; }
int md_setdsuspchar(int c) { return c; }
int md_suspchar(void) { return 0; }
int md_setsuspchar(int c) { return c; }
void md_sleep(int seconds) { host_pause(seconds * 1000); }

void md_init(void) {}
void md_normaluser(void) {}
void md_raw_standout(void) {}
void md_raw_standend(void) {}
void md_tstpsignal(void) {}
void md_tstphold(void) {}
void md_tstpresume(void) {}
void md_ignoreallsignals(void) {}
void md_onsignal_autosave(void) {}
void md_onsignal_exit(void) {}
void md_onsignal_default(void) {}
