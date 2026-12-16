/*
 * Dethrace's OS layer (harness/include/harness/os.h) for the PC test: files and directories
 * through POSIX, no signal handler, no sockets (network play is left out), never $HOME.
 * File lookup is case-insensitive in the last path component like upstream's os/linux.c
 * (the game asks for DOS names; data copied from a CD or zip may be lower case).
 * Writes are refused (logged): the test never changes the user's game folder, and the
 * printer will have nowhere to write either (SAFETY.md).
 */
#define _GNU_SOURCE
#include "harness/config.h"
#include "harness/os.h"

#include <dirent.h>
#include <libgen.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>

static char name_buf[1024];
static DIR* directory_iterator;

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
    struct stat st;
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
    if (fstat(fileno(f), &st) != 0) {
        return;
    }
    shown = path; /* from the game's DATA/ on: the last "DATA/" in the path */
    for (p = path; (p = strcasestr(p, "DATA/")) != NULL; p++) {
        shown = p;
    }
    printf("file %ld %s\n", (long)st.st_size, shown);
    files_new++;
    bytes_new += (unsigned long long)st.st_size;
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
    directory_iterator = opendir(path);
    if (directory_iterator == NULL) {
        return NULL;
    }
    return OS_GetNextFileInDirectory();
}

char* OS_GetNextFileInDirectory(void) {
    struct dirent* entry;

    if (directory_iterator == NULL) {
        return NULL;
    }
    while ((entry = readdir(directory_iterator)) != NULL) {
        if (entry->d_type == DT_REG) {
            return entry->d_name;
        }
    }
    closedir(directory_iterator);
    directory_iterator = NULL;
    return NULL;
}

FILE* OS_fopen(const char* pathname, const char* mode) {
    char dir_buf[1024];
    char base_buf[1024];
    char* dir_name;
    char* base_name;
    DIR* d;
    struct dirent* e;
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
    d = opendir(dir_name);
    if (d == NULL) {
        return NULL;
    }
    while ((e = readdir(d)) != NULL) {
        if (strcasecmp(base_name, e->d_name) == 0) {
            snprintf(name_buf, sizeof(name_buf), "%s/%s", dir_name, e->d_name);
            f = fopen(name_buf, mode);
            if (f != NULL) {
                log_open(f, name_buf);
            }
            break;
        }
    }
    closedir(d);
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
