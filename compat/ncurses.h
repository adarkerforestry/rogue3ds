/* Redirects #include <ncurses.h> in vendor/umoria/source/io.c to our stand-in curses.h. */
#ifndef DC_NCURSES_SHIM_H
#define DC_NCURSES_SHIM_H
#include "curses.h"
#endif
