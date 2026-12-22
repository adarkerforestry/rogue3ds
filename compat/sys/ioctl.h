/* Minimal stub for vendor/umoria/source/io.c on platforms without <sys/ioctl.h> (e.g. 3DS newlib).
 */
#ifndef DC_SYS_IOCTL_STUB_H
#define DC_SYS_IOCTL_STUB_H
#ifndef TIOCGLTC
#define TIOCGLTC 0
#define TIOCGETP 0
#define TIOCGETC 0
#define TIOCSLTC 0
#define TIOCSETP 0
#define TIOCSETC 0
#define TIOCLGET 0
#define TIOCLSET 0
#define TCGETA 0
#define TCSETA 0
#define TCSETAF 0
#define TCSETAW 0
#endif
#endif
