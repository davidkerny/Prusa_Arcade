// Minimal newlib hooks. malloc() gets main SRAM between .bss and the end of RAM;
// The emulator itself uses no heap (newlib may, for printf formatting).
#include <errno.h>
#include <stddef.h>
#include <sys/stat.h>

extern char _heap_start, _heap_end;
static char *heap_ptr = &_heap_start;

void *_sbrk(ptrdiff_t incr) {
    if (incr < 0 || heap_ptr + incr > &_heap_end) {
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

extern void board_reboot_to_bootloader(void) __attribute__((noreturn));
void _exit(int status) { (void)status; board_reboot_to_bootloader(); }

#include <sys/times.h>
extern volatile unsigned int g_ms;
clock_t _times(struct tms *t) {
    const clock_t c = (clock_t)g_ms;
    if (t) { t->tms_utime = c; t->tms_stime = 0; t->tms_cutime = 0; t->tms_cstime = 0; }
    return c;
}
void _init(void) {}
void _fini(void) {}
