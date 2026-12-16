/*
 * Dethrace's OS layer (harness/include/harness/os.h) for the PC test: files and directories
 * through POSIX, no signal handler, no sockets (network play is left out), never $HOME.
 * File lookup is case-insensitive in the last path component like upstream's os/linux.c
 * (the game asks for DOS names; data copied from a CD or zip may be lower case).
 * Writes are refused (logged): the test never changes the user's game folder, and the
 * printer will have nowhere to write either (SAFETY.md).
 * CARMA_EMU (make emu): newlib has no directories, so listings go to the emulator through ARM
 * semihosting operations of its own (tools/emu/run.py), and it opens names case-insensitively.
 */
#define _GNU_SOURCE
#include "harness/config.h"
#include "harness/os.h"

#include <libgen.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

static char name_buf[1024];

/* ---- directories: dir_open(), dir_next() (regular files only), dir_close() --------------- */
#ifdef CARMA_EMU
#define EMU_OPENDIR 0x100  /* {path, length} -> handle, -1 if none */
#define EMU_READDIR 0x101  /* {handle, buffer, size} -> name length, 0 at the end */
#define EMU_CLOSEDIR 0x102 /* {handle} */

static int semihost(int op, void* arg) {
    register int r0 __asm__("r0") = op;
    register void* r1 __asm__("r1") = arg;
    __asm__ volatile("bkpt 0xab" : "+r"(r0) : "r"(r1) : "memory");
    return r0;
}

typedef struct {
    int handle;
    char name[256];
} dir_t;

static dir_t* dir_open(const char* path) {
    static dir_t dirs[4];
    unsigned i;
    int args[2];
    int h;

    args[0] = (int)path;
    args[1] = (int)strlen(path);
    h = semihost(EMU_OPENDIR, args);
    if (h < 0) {
        return NULL;
    }
    for (i = 0; i < 4; i++) {
        if (dirs[i].handle == 0) {
            dirs[i].handle = h + 1;
            return &dirs[i];
        }
    }
    args[0] = h;
    semihost(EMU_CLOSEDIR, args);
    return NULL;
}

static const char* dir_next(dir_t* d) {
    int args[3];
    int n;

    args[0] = d->handle - 1;
    args[1] = (int)d->name;
    args[2] = (int)sizeof(d->name) - 1;
    n = semihost(EMU_READDIR, args);
    if (n <= 0) {
        return NULL;
    }
    d->name[n] = '\0';
    return d->name;
}

static void dir_close(dir_t* d) {
    int args[1];
    args[0] = d->handle - 1;
    semihost(EMU_CLOSEDIR, args);
    d->handle = 0;
}
#else
#include <dirent.h>

typedef DIR dir_t;

static dir_t* dir_open(const char* path) {
    return opendir(path);
}

static const char* dir_next(dir_t* d) {
    struct dirent* e;
    while ((e = readdir(d)) != NULL) {
        if (e->d_type == DT_REG) {
            return e->d_name;
        }
    }
    return NULL;
}

static void dir_close(dir_t* d) {
    closedir(d);
}
#endif

static dir_t* directory_iterator;

/*
 * The files the game reads: each path once in the log ("file SIZE PATH", the path from DATA/
 * on), and at each script mem step the number and bytes of the files first read since the
 * previous one (carma_files_report(), plat_host.c): what a race loads and how much.
 */
#define FILES_MAX 4096
static unsigned long file_hash[FILES_MAX];
static unsigned file_count, files_new;
static unsigned long long bytes_new;

static void log_open(FILE* f, const char* path) {
    unsigned long h = 5381;
    const char* p;
    const char* shown;
    long size;
    unsigned i;

    for (p = path; *p != '\0'; p++) {
        h = h * 33 + (unsigned char)(*p >= 'a' && *p <= 'z' ? *p - 32 : *p);
    }
    for (i = 0; i < file_count; i++) {
        if (file_hash[i] == h) {
            return;
        }
    }
    if (file_count < FILES_MAX) {
        file_hash[file_count++] = h;
    }
    if (fseek(f, 0, SEEK_END) != 0 || (size = ftell(f)) < 0 || fseek(f, 0, SEEK_SET) != 0) {
        return;
    }
    shown = path; /* from the game's DATA/ on: the last "DATA/" in the path */
    for (p = path; (p = strcasestr(p, "DATA/")) != NULL; p++) {
        shown = p;
    }
    printf("file %ld %s\n", size, shown);
    files_new++;
    bytes_new += (unsigned long long)size;
}

void carma_files_report(const char* tag) {
    printf("files %s: %u read for the first time, %llu bytes\n", tag, files_new, bytes_new);
    files_new = 0;
    bytes_new = 0;
}

void OS_InstallSignalHandler(char* program_name) {
    (void)program_name;
}

void OS_RemoveSignalHandler(void) {
}

char* OS_GetFirstFileInDirectory(char* path) {
    directory_iterator = dir_open(path);
    if (directory_iterator == NULL) {
        return NULL;
    }
    return OS_GetNextFileInDirectory();
}

char* OS_GetNextFileInDirectory(void) {
    const char* name;

    if (directory_iterator == NULL) {
        return NULL;
    }
    name = dir_next(directory_iterator);
    if (name != NULL) {
        return (char*)name;
    }
    dir_close(directory_iterator);
    directory_iterator = NULL;
    return NULL;
}

FILE* OS_fopen(const char* pathname, const char* mode) {
    char dir_buf[1024];
    char base_buf[1024];
    char* dir_name;
    char* base_name;
    dir_t* d;
    const char* e;
    FILE* f;

    if (strpbrk(mode, "wa+") != NULL) {
        printf("file write refused: %s (%s)\n", pathname, mode);
        return NULL;
    }
    f = fopen(pathname, mode);
    if (f != NULL) {
        log_open(f, pathname);
        return f;
    }
    if (strlen(pathname) >= sizeof(dir_buf) - 2) {
        return NULL;
    }
    strcpy(dir_buf, pathname);
    strcpy(base_buf, pathname);
    dir_name = dirname(dir_buf);
    base_name = basename(base_buf);
    d = dir_open(dir_name);
    if (d == NULL) {
        return NULL;
    }
    while ((e = dir_next(d)) != NULL) {
        if (strcasecmp(base_name, e) == 0) {
            snprintf(name_buf, sizeof(name_buf), "%s/%s", dir_name, e);
            f = fopen(name_buf, mode);
            if (f != NULL) {
                log_open(f, name_buf);
            }
            break;
        }
    }
    dir_close(d);
    return f;
}

size_t OS_ConsoleReadPassword(char* pBuffer, size_t pBufferLen) {
    if (pBufferLen > 0) {
        pBuffer[0] = '\0';
    }
    return 0;
}

char* OS_Dirname(const char* path) {
    snprintf(name_buf, sizeof(name_buf), "%s", path);
    return dirname(name_buf);
}

char* OS_Basename(const char* path) {
    snprintf(name_buf, sizeof(name_buf), "%s", path);
    return basename(name_buf);
}

char* OS_GetWorkingDirectory(char* argv0) {
    return OS_Dirname(argv0);
}

int OS_GetPrefPath(char* dest, char* name) {
    (void)dest;
    (void)name;
    return -1;
}

int OS_GetAdapterAddress(char* name, void* pSockaddr_in) {
    (void)name;
    (void)pSockaddr_in;
    return 0;
}

int OS_InitSockets(void) {
    return -1;
}

void OS_CleanupSockets(void) {
}

int OS_GetLastSocketError(void) {
    return 0;
}

int OS_SetSocketNonBlocking(int socket) {
    (void)socket;
    return -1;
}

int OS_CloseSocket(int socket) {
    (void)socket;
    return 0;
}
