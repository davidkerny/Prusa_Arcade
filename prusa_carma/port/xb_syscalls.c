/*
 * newlib's system calls for the game's printer image (port/xb_plat.h), in both lives:
 *
 * - the builder: ARM semihosting (bkpt 0xab), served by tools/emu/run.py: files, console, exit,
 *   and malloc's memory in the emulator's own region (__emu_heap_start, tools/printer/printer.ld);
 * - the printer: the console goes to the board's log (platform/xbuddy), nothing opens a file,
 *   and there is no malloc heap: the race allocates from port/xb_heap.c.
 */
#include "xb_plat.h"

#include <errno.h>
#include <fcntl.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/times.h>
#include <unistd.h>

extern uint8_t __emu_heap_start[], __emu_heap_end[]; /* tools/printer/printer.ld */
void xb_log_write(const char* s, unsigned int len);  /* xb_boot.c / the board's log */
void xb_fatal(const char* what);                     /* xb_boot.c */

static int semihost(int op, const void* arg) {
    register int r0 __asm__("r0") = op;
    register const void* r1 __asm__("r1") = arg;
    __asm__ volatile("bkpt 0xab" : "+r"(r0) : "r"(r1) : "memory");
    return r0;
}

#define SYS_OPEN 0x01
#define SYS_CLOSE 0x02
#define SYS_WRITE 0x05
#define SYS_READ 0x06
#define SYS_ISTTY 0x09
#define SYS_SEEK 0x0A
#define SYS_FLEN 0x0C
#define SYS_CLOCK 0x10
#define SYS_TIME 0x11
#define SYS_EXIT 0x18

/* file descriptors: 0-2 the console, then the emulator's handles + 3 (kept small and positive) */
#define NFILES 24
static struct {
    int handle; /* the emulator's, 0 free */
    int pos;
} files[NFILES] CARMA_EMU_DATA;
static int console CARMA_EMU_DATA;

static void console_open(void) {
    /* ":tt" opened for writing: the emulator's console handle */
    static const char tt[] = ":tt";
    int args[3];
    if (console == 0) {
        args[0] = (int)tt;
        args[1] = 4; /* "w" */
        args[2] = 3;
        console = semihost(SYS_OPEN, args) + 1; /* +1: 0 means not opened yet */
    }
}

int _open(const char* path, int flags, ...) {
    int args[3], mode, h, i;
    if (!carma_builder_flag) {
        errno = ENOENT;
        return -1;
    }
    switch (flags & (O_RDONLY | O_WRONLY | O_RDWR)) {
    case O_RDONLY: mode = 1; break; /* "rb" */
    case O_WRONLY: mode = (flags & O_APPEND) ? 9 : 5; break; /* "ab", "wb" */
    default: mode = (flags & O_TRUNC) ? 7 : (flags & O_APPEND) ? 11 : 3; break;
    }
    args[0] = (int)path;
    args[1] = mode;
    args[2] = (int)strlen(path);
    h = semihost(SYS_OPEN, args);
    if (h < 0) {
        errno = ENOENT;
        return -1;
    }
    for (i = 0; i < NFILES; i++) {
        if (files[i].handle == 0) {
            files[i].handle = h;
            files[i].pos = 0;
            return i + 3;
        }
    }
    {
        int c = h;
        semihost(SYS_CLOSE, &c);
    }
    errno = EMFILE;
    return -1;
}

static int* handle_of(int fd) {
    if (!carma_builder_flag || fd < 3 || fd >= NFILES + 3 || files[fd - 3].handle == 0) {
        errno = EBADF;
        return NULL;
    }
    return &files[fd - 3].handle;
}

int _close(int fd) {
    int* h = handle_of(fd);
    if (h == NULL) {
        return -1;
    }
    semihost(SYS_CLOSE, h);
    *h = 0;
    return 0;
}

int _write(int fd, const char* buf, int len) {
    int args[3], left;
    if (!carma_builder_flag) {
        xb_log_write(buf, (unsigned)len);
        return len;
    }
    if (fd < 3) {
        console_open();
        args[0] = console - 1;
    } else {
        int* h = handle_of(fd);
        if (h == NULL) {
            return -1;
        }
        args[0] = *h;
    }
    args[1] = (int)buf;
    args[2] = len;
    left = semihost(SYS_WRITE, args);
    if (fd >= 3) {
        files[fd - 3].pos += len - left;
    }
    return len - left;
}

/* handle_of() refuses files on the printer, so the calls below only reach them in the builder */
int _read(int fd, char* buf, int len) {
    int args[3], left;
    int* h;
    if (!carma_builder_flag || fd < 3) {
        return 0;
    }
    h = handle_of(fd);
    if (h == NULL) {
        return -1;
    }
    args[0] = *h;
    args[1] = (int)buf;
    args[2] = len;
    left = semihost(SYS_READ, args);
    files[fd - 3].pos += len - left;
    return len - left;
}

int _lseek(int fd, int off, int whence) {
    int args[2];
    int* h;
    if (fd < 3) {
        return 0;
    }
    h = handle_of(fd);
    if (h == NULL) {
        return -1;
    }
    if (whence == SEEK_CUR) {
        off += files[fd - 3].pos;
    } else if (whence == SEEK_END) {
        off += semihost(SYS_FLEN, h);
    }
    if (off < 0) {
        errno = EINVAL;
        return -1;
    }
    args[0] = *h;
    args[1] = off;
    if (semihost(SYS_SEEK, args) != 0) {
        errno = EINVAL;
        return -1;
    }
    files[fd - 3].pos = off;
    return off;
}

int _fstat(int fd, struct stat* st) {
    memset(st, 0, sizeof(*st));
    if (fd < 3) {
        st->st_mode = S_IFCHR;
        return 0;
    }
    if (handle_of(fd) == NULL) {
        return -1;
    }
    st->st_mode = S_IFREG;
    st->st_size = semihost(SYS_FLEN, handle_of(fd));
    st->st_blksize = 1024;
    return 0;
}

int _stat(const char* path, struct stat* st) {
    int fd = _open(path, O_RDONLY);
    int r;
    if (fd < 0) {
        return -1;
    }
    r = _fstat(fd, st);
    _close(fd);
    return r;
}

int _isatty(int fd) {
    return fd < 3;
}

int _unlink(const char* path) {
    (void)path;
    errno = EACCES;
    return -1;
}

int _link(const char* a, const char* b) {
    (void)a;
    (void)b;
    errno = EACCES;
    return -1;
}

int _getpid(void) {
    return 1;
}

int _kill(int pid, int sig) {
    (void)pid;
    (void)sig;
    if (carma_builder_flag) {
        semihost(SYS_EXIT, (void*)0x20023); /* ADP_Stopped_RunTimeErrorUnknown */
    }
    xb_fatal("abort");
    return -1;
}

void _exit(int status) {
    if (carma_builder_flag) {
        semihost(SYS_EXIT, status == 0 ? (void*)0x20026 : (void*)0x20023);
    }
    xb_fatal("exit");
    for (;;) {
    }
}

void* _sbrk(ptrdiff_t incr) {
    static uint8_t* brk CARMA_EMU_DATA = NULL;
    uint8_t* p;
    if (!carma_builder_flag) {
        errno = ENOMEM;
        return (void*)-1;
    }
    if (brk == NULL) {
        brk = __emu_heap_start;
    }
    if (brk + incr > __emu_heap_end) {
        errno = ENOMEM;
        return (void*)-1;
    }
    p = brk;
    brk += incr;
    return p;
}

clock_t _times(struct tms* t) {
    clock_t c = carma_builder_flag ? (clock_t)semihost(SYS_CLOCK, NULL) : 0;
    if (t != NULL) {
        memset(t, 0, sizeof(*t));
        t->tms_utime = c;
    }
    return c;
}

int _gettimeofday(struct timeval* tv, void* tz) {
    (void)tz;
    tv->tv_sec = carma_builder_flag ? semihost(SYS_TIME, NULL) : 0;
    tv->tv_usec = 0;
    return 0;
}

/* no crt objects (-nostartfiles): __libc_init_array's and _fini's empty hooks */
void _init(void) {
}

void _fini(void) {
}
