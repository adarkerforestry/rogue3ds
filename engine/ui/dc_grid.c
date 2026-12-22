#include "dc_grid.h"

#include <string.h>

const char *grid_line(const char *text, int width, char *out)
{
    int n = (int)strcspn(text, "\n"), cut = n;
    if (n > width) {
        for (cut = width; cut > 0 && text[cut] != ' '; cut--)
            ;
        if (cut == 0) {
            cut = width;
        }
    }
    memcpy(out, text, (size_t)cut);
    out[cut] = '\0';
    while (cut < n && text[cut] == ' ') {
        cut++;
    }
    return text + cut;
}

bool grid_next(GridText *t, int width, int set_in, char *out)
{
    if (*t->rest == '\0') {
        return false;
    }
    const int in = t->broken ? set_in : 0;
    memset(out, ' ', (size_t)in);
    t->rest = grid_line(t->rest, width - in, out + in);
    t->broken = *t->rest != '\0' && *t->rest != '\n';
    t->rest += *t->rest == '\n';
    return true;
}

int grid_lines(const char *text, int width)
{
    char line[GRID_COLS + 1];
    int n = 0;
    for (GridText t = { text, false }; grid_next(&t, width, 0, line); n++)
        ;
    return n;
}
