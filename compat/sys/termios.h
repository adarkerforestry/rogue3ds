/* Minimal stub for vendor/umoria/source/io.c on platforms without <sys/termios.h> (e.g. 3DS
 * newlib). */
#ifndef DC_SYS_TERMIOS_STUB_H
#define DC_SYS_TERMIOS_STUB_H

#ifndef NCCS
#define NCCS 32
#endif
#ifndef VINTR
#define VINTR 0
#define VQUIT 1
#define VERASE 2
#define VKILL 3
#define VEOF 4
#define VEOL 5
#define VEOL2 6
#define VMIN 7
#define VTIME 8
#endif
#ifndef ECHO
#define ECHO 0x0008
#define ICANON 0x0002
#define ISIG 0x0001
#define OPOST 0x0001
#define IGNBRK 0x0001
#define BRKINT 0x0002
#define ICRNL 0x0100
#define ONLCR 0x0004
#endif

typedef unsigned int tcflag_t;
typedef unsigned char cc_t;
typedef unsigned int speed_t;

struct termios {
    tcflag_t c_iflag, c_oflag, c_cflag, c_lflag;
    cc_t c_cc[NCCS];
};

struct termio {
    unsigned short c_iflag, c_oflag, c_cflag, c_lflag;
    unsigned char c_line;
    unsigned char c_cc[NCCS];
};

struct sgttyb {
    char sg_ispeed, sg_ospeed, sg_erase, sg_kill;
    short sg_flags;
};

struct tchars {
    char t_intrc, t_quitc, t_startc, t_stopc, t_eofc, t_brkc;
};

struct ltchars {
    char t_suspc, t_dsuspc, t_rprntc, t_flushc, t_werasc, t_lnextc;
};

#ifndef TCSANOW
#define TCSANOW 0
#endif

static inline int tcgetattr(int fd, struct termios *t)
{
    (void)fd;
    if (!t) {
        return -1;
    }
    *t = (struct termios){ 0 };
    return 0;
}
static inline int tcsetattr(int fd, int a, const struct termios *t)
{
    (void)fd;
    (void)a;
    (void)t;
    return 0;
}

#endif
