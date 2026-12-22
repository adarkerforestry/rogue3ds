#ifndef DC_TERMINAL_H
#define DC_TERMINAL_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define DC_DEFAULT_ROWS 24
#define DC_DEFAULT_COLS 80
#define DC_TERMINAL_LIMIT UINT8_MAX

typedef uint32_t DcCell;

#define DC_GLYPH_MASK UINT32_C(0xff)
#define DC_STANDOUT UINT32_C(0x100)
#define DC_COLOR_FLAG UINT32_C(0x200)
#define DC_FOREGROUND_SHIFT 10
#define DC_BACKGROUND_SHIFT 18
#define DC_PALETTE_MASK UINT32_C(0xff)

static inline DcCell dc_color(uint8_t foreground, uint8_t background)
{
    return DC_COLOR_FLAG | ((DcCell)foreground << DC_FOREGROUND_SHIFT)
           | ((DcCell)background << DC_BACKGROUND_SHIFT);
}

/* One active terminal. Call its API on the game thread and publish copies to other threads. */
bool dc_term_configure(int rows, int cols); /* Before initscr(), or after dc_term_reset(). */
int dc_term_rows(void);
int dc_term_cols(void);
void dc_term_reset(void);
void dc_term_before_key(void);

/* A copy of every window, and all of them as they were then. For saving, which may draw and has to
 * leave no trace. Between the two no window is really deleted. NULL when there is no memory. */
void *dc_term_keep(void);
void dc_term_put_back(void *kept);

/* Supplied by the host. The line buffer can hold max characters plus a terminator. */
void dc_term_on_refresh(void);
int dc_term_read_line(char *out, int max);
int dc_term_read_key(void);

#endif
