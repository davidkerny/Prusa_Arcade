/*
 * The render test built exactly as the printer's code (arm-none-eabi-gcc, Cortex-M4F,
 * single-precision FPU, newlib-nano) but run as a Linux process under qemu-arm: newlib's
 * system calls by `svc 0` (prusa_duke3d's cachegen does the same with its firmware).
 *
 * Counts every call of the software double-precision helpers (__aeabi_d*, wrapped at link
 * time with -Wl,--wrap): on the M4F each costs tens of cycles (division: hundreds), so the
 * count per frame is the floor of what double maths costs the renderer there.
 *
 *   qemu-arm build/m4-render/render_test - 8 nodev      (make m4-render-test)
 */
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/times.h>

static long sys_call(long n, long a, long b, long c) {
    register long r7 __asm__("r7") = n;
    register long r0 __asm__("r0") = a;
    register long r1 __asm__("r1") = b;
    register long r2 __asm__("r2") = c;
    __asm__ volatile("svc 0" : "+r"(r0) : "r"(r7), "r"(r1), "r"(r2) : "memory");
    return r0;
}

int _write(int fd, const char* buf, int len) {
    return (int)sys_call(4, fd, (long)buf, len);
}
int _read(int fd, char* buf, int len) {
    (void)fd;
    (void)buf;
    (void)len;
    return 0;
}
/* Files only for the test's shots (the firmware's _open refuses everything): newlib's
 * O_ flags to Linux's. */
int _open(const char* name, int flags, int mode) {
    long lf = flags & 3; /* O_RDONLY / O_WRONLY / O_RDWR */
    if (flags & 0x0200) {
        lf |= 0100; /* O_CREAT */
    }
    if (flags & 0x0400) {
        lf |= 01000; /* O_TRUNC */
    }
    if (flags & 0x0008) {
        lf |= 02000; /* O_APPEND */
    }
    return (int)sys_call(5, (long)name, lf, mode ? mode : 0644);
}
int _close(int fd) {
    return (int)sys_call(6, fd, 0, 0);
}
int _lseek(int fd, int off, int whence) {
    (void)fd;
    (void)off;
    (void)whence;
    return 0;
}
int _fstat(int fd, struct stat* st) {
    (void)fd;
    st->st_mode = S_IFCHR;
    return 0;
}
int _isatty(int fd) {
    (void)fd;
    return 1;
}
int _getpid(void) {
    return 1;
}
int _kill(int pid, int sig) {
    (void)pid;
    (void)sig;
    errno = EINVAL;
    return -1;
}
void _exit(int status) {
    sys_call(248, status, 0, 0); /* exit_group */
    for (;;) {
    }
}
clock_t _times(struct tms* t) {
    if (t) {
        memset(t, 0, sizeof(*t));
    }
    return 0;
}
int _gettimeofday(void* tv, void* tz) {
    (void)tv;
    (void)tz;
    return -1;
}

static char heap[16u << 20] __attribute__((aligned(8)));
static char* heap_ptr = heap;
void* _sbrk(int incr) {
    char* prev = heap_ptr;
    if (incr < 0 || heap_ptr + incr > heap + sizeof(heap)) {
        errno = ENOMEM;
        return (void*)-1;
    }
    heap_ptr += incr;
    return prev;
}

/* ---- double helpers, counted ----------------------------------------------------------- */
enum { D_ADD, D_SUB, D_MUL, D_DIV, F2D, D2F, I2D, UI2D, D2IZ, D2UIZ, D_CMP, D_N };
static const char* const d_names[D_N] = { "dadd", "dsub", "dmul", "ddiv", "f2d", "d2f", "i2d", "ui2d", "d2iz", "d2uiz", "dcmp" };
/* M4F cycles per call, rough (libgcc's soft double, Thumb-2): for the estimate only */
static const unsigned d_cycles[D_N] = { 60, 60, 70, 400, 20, 30, 25, 25, 25, 25, 30 };
static unsigned long long d_count[D_N];

/* Who calls them: return addresses, counted (arm-none-eabi-addr2line -f names them). */
#define CALLERS 4096
static struct {
    uintptr_t pc;
    unsigned long long n;
} callers[CALLERS];

static void count_caller(uintptr_t pc) {
    unsigned h = (unsigned)(pc >> 1) % CALLERS, i;
    for (i = 0; i < CALLERS; i++, h = (h + 1) % CALLERS) {
        if (callers[h].pc == pc || callers[h].pc == 0) {
            callers[h].pc = pc;
            callers[h].n++;
            return;
        }
    }
}

/* All scenes: every return address with double helper calls, most first. */
void carma_callers_report(void) {
    int k, i;
    for (k = 0; k < CALLERS; k++) {
        int best = -1;
        for (i = 0; i < CALLERS; i++) {
            if (callers[i].n != 0 && (best < 0 || callers[i].n > callers[best].n)) {
                best = i;
            }
        }
        if (best < 0) {
            break;
        }
        printf("dcaller 0x%08lx %lu\n", (unsigned long)callers[best].pc, (unsigned long)callers[best].n);
        callers[best].n = 0;
    }
}

#define AAPCS __attribute__((pcs("aapcs")))
#define WRAP2(name, idx)                                     \
    AAPCS double __real_##name(double, double);              \
    AAPCS double __wrap_##name(double a, double b) {         \
        d_count[idx]++;                                      \
        count_caller((uintptr_t)__builtin_return_address(0)); \
        return __real_##name(a, b);                          \
    }
WRAP2(__aeabi_dadd, D_ADD)
WRAP2(__aeabi_dsub, D_SUB)
WRAP2(__aeabi_drsub, D_SUB)
WRAP2(__aeabi_dmul, D_MUL)
WRAP2(__aeabi_ddiv, D_DIV)
AAPCS double __real___aeabi_f2d(float);
AAPCS double __wrap___aeabi_f2d(float a) {
    d_count[F2D]++;
    count_caller((uintptr_t)__builtin_return_address(0));
    return __real___aeabi_f2d(a);
}
AAPCS float __real___aeabi_d2f(double);
AAPCS float __wrap___aeabi_d2f(double a) {
    d_count[D2F]++;
    count_caller((uintptr_t)__builtin_return_address(0));
    return __real___aeabi_d2f(a);
}
AAPCS double __real___aeabi_i2d(int);
AAPCS double __wrap___aeabi_i2d(int a) {
    d_count[I2D]++;
    count_caller((uintptr_t)__builtin_return_address(0));
    return __real___aeabi_i2d(a);
}
AAPCS double __real___aeabi_ui2d(unsigned);
AAPCS double __wrap___aeabi_ui2d(unsigned a) {
    d_count[UI2D]++;
    count_caller((uintptr_t)__builtin_return_address(0));
    return __real___aeabi_ui2d(a);
}
AAPCS int __real___aeabi_d2iz(double);
AAPCS int __wrap___aeabi_d2iz(double a) {
    d_count[D2IZ]++;
    count_caller((uintptr_t)__builtin_return_address(0));
    return __real___aeabi_d2iz(a);
}
AAPCS unsigned __real___aeabi_d2uiz(double);
AAPCS unsigned __wrap___aeabi_d2uiz(double a) {
    d_count[D2UIZ]++;
    count_caller((uintptr_t)__builtin_return_address(0));
    return __real___aeabi_d2uiz(a);
}
#define WRAPCMP(name)                                        \
    AAPCS int __real_##name(double, double);                 \
    AAPCS int __wrap_##name(double a, double b) {            \
        d_count[D_CMP]++;                                    \
        count_caller((uintptr_t)__builtin_return_address(0)); \
        return __real_##name(a, b);                          \
    }
WRAPCMP(__aeabi_dcmpeq)
WRAPCMP(__aeabi_dcmplt)
WRAPCMP(__aeabi_dcmple)
WRAPCMP(__aeabi_dcmpge)
WRAPCMP(__aeabi_dcmpgt)
WRAPCMP(__aeabi_dcmpun)

/* Called by render_test.c after each scene (a weak no-op there). */
void carma_scene_report(const char* name, int frames) {
    unsigned long long cycles = 0, ops = 0;
    char line[256];
    int i, n;
    n = snprintf(line, sizeof line, "doubles %s per frame:", name);
    for (i = 0; i < D_N; i++) {
        if (d_count[i] != 0) {
            n += snprintf(line + n, sizeof line - n, " %s %lu", d_names[i], (unsigned long)(d_count[i] / (unsigned)frames));
        }
        ops += d_count[i];
        cycles += d_count[i] * d_cycles[i];
        d_count[i] = 0;
    }
    /* newlib-nano's printf has no %llu */
    printf("%s; ~%lu M4F cycles = %lu.%lu ms at 168 MHz\n", line, (unsigned long)(cycles / (unsigned)frames),
        (unsigned long)(cycles / (unsigned)frames / 168000), (unsigned long)(cycles / (unsigned)frames / 16800 % 10));
    (void)ops;
}

/* ---- entry: the kernel's stack holds argc, argv[], 0, envp[], 0 ------------------------------ */
extern int main(int argc, char** argv);
extern char** environ;

/* Without arguments: the test as make m4-render-test runs it. */
__attribute__((noreturn, used)) void m4_start_c(long* sp) {
    static char a0[] = "render_test", a1[] = "build/m4-render", a2[] = "8", a3[] = "nodev";
    static char* fixed[] = { a0, a1, a2, a3, 0 };
    int argc = (int)sp[0];
    char** argv = (char**)(sp + 1);
    int r;
    environ = argv + argc + 1; /* RENDER_SCENE (render_test.c) */
    if (argc < 2) {
        argc = 4;
        argv = fixed;
    }
    r = main(argc, argv);
    carma_callers_report();
    _exit(r);
}

__attribute__((naked, noreturn)) void _start(void) {
    __asm__ volatile("mov r0, sp\n\tbl m4_start_c");
}
