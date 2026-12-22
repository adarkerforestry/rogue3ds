/*
 * Everything that is written to the card, in order, on a thread of its own. What goes in is kept in
 * memory at once, so neither the picture nor the game waits: a large or nearly full card can take
 * 12 seconds over a single new file.
 */
#ifndef DC_LATER_H
#define DC_LATER_H

#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>

typedef void (*LaterDone)(bool good); /* on the writing thread */

void later_start(void);
void later_stop(void); /* writes what is left */

/* What is put into the FILE goes to the end of the file at path. Close it as usual. After a failed
 * write the rest of that file is given up until later_fresh: better to keep just the start than
 * have a gap. */
FILE *later_open(const char *path);
void later_fresh(const char *path); /* starts the file again */
/* One complete file. The old one stays readable until the new one is whole, also when the power
 * goes. Takes the data over (malloc'd). False when there was no memory to remember it; the data is
 * freed. */
bool later_replace(const char *path, void *data, size_t size, LaterDone done);
void later_remove(const char *path, LaterDone done); /* with its backup */
bool later_run(void (*work)(void)); /* anything else that has to come after what is waiting */

bool later_idle(void);
void later_wait(void); /* until everything so far is on the card. Not for the thread that draws */

/* The file at path, or the backup a power cut left behind; malloc'd, or NULL. */
void *later_read(const char *path, size_t *size);

#endif
