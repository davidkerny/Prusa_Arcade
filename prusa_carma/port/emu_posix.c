/*
 * make emu only: the few POSIX calls the game and the PC test's platform layer make that newlib
 * has not: chdir() and getcwd() through ARM semihosting operations of the emulator's own
 * (tools/emu/run.py: it opens the game's relative paths from that directory), dirname() and
 * basename() (POSIX semantics, in place).
 */
#include <errno.h>
#include <string.h>

#define EMU_CHDIR 0x103  /* {path, length} -> 0, or -1 */
#define EMU_GETCWD 0x104 /* {buffer, size} -> length, or -1 if it does not fit */

static int semihost(int op, void* arg) {
    register int r0 __asm__("r0") = op;
    register void* r1 __asm__("r1") = arg;
    __asm__ volatile("bkpt 0xab" : "+r"(r0) : "r"(r1) : "memory");
    return r0;
}

int chdir(const char* path) {
    int args[2];
    args[0] = (int)path;
    args[1] = (int)strlen(path);
    if (semihost(EMU_CHDIR, args) != 0) {
        errno = ENOENT;
        return -1;
    }
    return 0;
}

char* getcwd(char* buf, size_t size) {
    int args[2];
    int n;
    args[0] = (int)buf;
    args[1] = (int)size;
    n = semihost(EMU_GETCWD, args);
    if (n < 0 || (size_t)n >= size) {
        errno = ERANGE;
        return NULL;
    }
    buf[n] = '\0';
    return buf;
}

char* dirname(char* path) {
    static char dot[] = ".";
    char* slash;
    size_t n;

    if (path == NULL || path[0] == '\0') {
        return dot;
    }
    n = strlen(path);
    while (n > 1 && path[n - 1] == '/') {
        path[--n] = '\0';
    }
    slash = strrchr(path, '/');
    if (slash == NULL) {
        return dot;
    }
    while (slash > path && slash[-1] == '/') {
        slash--;
    }
    if (slash == path) {
        path[1] = '\0';
        return path;
    }
    *slash = '\0';
    return path;
}

char* basename(char* path) {
    static char dot[] = ".";
    char* slash;
    size_t n;

    if (path == NULL || path[0] == '\0') {
        return dot;
    }
    n = strlen(path);
    while (n > 1 && path[n - 1] == '/') {
        path[--n] = '\0';
    }
    slash = strrchr(path, '/');
    return slash != NULL && slash[1] != '\0' ? slash + 1 : path;
}
