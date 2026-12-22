/* Rogue's own header is from 1983: no need for compiler warnings on it. */
#pragma GCC system_header
#include "curses.h"
#include "rogue.h"
#include "score.h"
extern bool terse, jump, see_floor, passgo;
extern char prbuf[2 * MAXSTR];
/* These would replace the engine's words too. */
#undef pack
#undef hero
#undef when
#undef otherwise
#undef until
#define CARRIED (player.t_pack)
