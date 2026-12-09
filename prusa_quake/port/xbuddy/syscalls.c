// Minimal newlib hooks. malloc() gets main SRAM between .bss and the end of RAM;
// Z_Init() then takes almost all of it as Doom's zone heap.
#include <errno.h>
#include <stddef.h>
#include <sys/stat.h>
#include <stdio.h>

extern char _heap_start, _heap_end;
static char *heap_ptr = &_heap_start;

void *_sbrk(ptrdiff_t incr) {
    if (incr < 0 || heap_ptr + incr > &_heap_end) { // no heap in prusa_quake: malloc gets NULL
        errno = ENOMEM;
        return (void *)-1;
    }
    char *prev = heap_ptr;
    heap_ptr += incr;
    return prev;
}

void xb_log_write(const char *s, unsigned int len);
int _write(int fd, const char *buf, int len) { (void)fd; xb_log_write(buf, (unsigned)len); return len; }
int _read(int fd, char *buf, int len) { (void)fd; (void)buf; (void)len; return 0; }
int _close(int fd) { (void)fd; return -1; }
int _lseek(int fd, int off, int whence) { (void)fd; (void)off; (void)whence; return 0; }
int _fstat(int fd, struct stat *st) { (void)fd; st->st_mode = S_IFCHR; return 0; }
int _isatty(int fd) { (void)fd; return 1; }
int _getpid(void) { return 1; }
int _kill(int pid, int sig) { (void)pid; (void)sig; errno = EINVAL; return -1; }

// prusa_quake: exit/abort/assert show the error screen (they used to reboot into the
// bootloader silently: with no .bbf on the stick that looked like a reset loop, 0.1.0).
extern void fatal_fault(const char *what) __attribute__((noreturn));
extern void plat_fatal(const char *msg) __attribute__((noreturn));
void _exit(int status) { (void)status; fatal_fault("exit()/abort() called"); }
void __assert_func(const char *file, int line, const char *func, const char *expr) {
    static char m[120];
    snprintf(m, sizeof m, "assert %s in %s (%s:%d)", expr ? expr : "?", func ? func : "?", file ? file : "?", line);
    plat_fatal(m);
}

#include <sys/times.h>
extern volatile unsigned int g_ms;
clock_t _times(struct tms *t) {
    const clock_t c = (clock_t)g_ms;
    if (t) { t->tms_utime = c; t->tms_stime = 0; t->tms_cutime = 0; t->tms_cstime = 0; }
    return c;
}
void _init(void) {}
void _fini(void) {}
