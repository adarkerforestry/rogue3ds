/* The messages of this game, as far back as there is room for. */
#ifndef DC_LOG_H
#define DC_LOG_H

#include <stddef.h>

#define LOG_WIDTH 240

#define LOG_LINES 60
#define LOG_TEXT_MAX (LOG_LINES * (LOG_WIDTH + 8))

typedef struct {
    char line[LOG_LINES][LOG_WIDTH + 1];
    int times[LOG_LINES]; /* in a row */
    int count, first;
} MessageLog;

void log_add(MessageLog *log, const char *message);
void log_text(const MessageLog *log, char *out, size_t size); /* the oldest first */

#endif
