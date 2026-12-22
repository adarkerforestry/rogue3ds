#include "dc_log.h"

#include <stdio.h>
#include <string.h>

void log_add(MessageLog *log, const char *message)
{
    if (message[0] == '\0') {
        return;
    }
    if (log->count > 0) {
        const int last = (log->first + log->count - 1) % LOG_LINES;
        if (strcmp(log->line[last], message) == 0) {
            log->times[last]++;
            return;
        }
    }
    if (log->count == LOG_LINES) {
        log->first = (log->first + 1) % LOG_LINES, log->count--;
    }
    const int at = (log->first + log->count++) % LOG_LINES;
    snprintf(log->line[at], sizeof log->line[at], "%s", message);
    log->times[at] = 1;
}

void log_text(const MessageLog *log, char *out, size_t size)
{
    size_t n = 0;
    out[0] = '\0';
    for (int i = 0; i < log->count && n < size; i++) {
        const int at = (log->first + i) % LOG_LINES;
        n += (size_t)snprintf(out + n, size - n, log->times[at] > 1 ? "%s%s (%d times)" : "%s%s",
                              i > 0 ? "\n" : "", log->line[at], log->times[at]);
    }
}
