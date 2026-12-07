// vfs on the PC: "/" is a folder given on the command line (stands in for the USB drive).
#include "vfs.h"

#include <dirent.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

static char root[256] = ".";
static FILE *files[VFS_MAX_FILES];
static DIR *dir;
static char dir_path[512];

void vfs_host_set_root(const char *r) { snprintf(root, sizeof root, "%s", r); }

static void full(char *out, size_t n, const char *path) { snprintf(out, n, "%s/%s", root, path[0] == '/' ? path + 1 : path); }

bool vfs_ready(void) { return true; }

vfs_file_t vfs_open(const char *path, bool write) {
    char p[512];
    full(p, sizeof p, path);
    for (int i = 0; i < VFS_MAX_FILES; i++) {
        if (!files[i]) {
            files[i] = fopen(p, write ? "wb" : "rb");
            return files[i] ? i : -1;
        }
    }
    return -1;
}

int32_t vfs_read(vfs_file_t f, void *buf, uint32_t n) { return f < 0 ? -1 : (int32_t)fread(buf, 1, n, files[f]); }
int32_t vfs_write(vfs_file_t f, const void *buf, uint32_t n) { return f < 0 ? -1 : (int32_t)fwrite(buf, 1, n, files[f]); }
bool vfs_seek(vfs_file_t f, uint32_t pos) { return f >= 0 && fseek(files[f], (long)pos, SEEK_SET) == 0; }

uint32_t vfs_size(vfs_file_t f) {
    if (f < 0)
        return 0;
    const long cur = ftell(files[f]);
    fseek(files[f], 0, SEEK_END);
    const long n = ftell(files[f]);
    fseek(files[f], cur, SEEK_SET);
    return (uint32_t)n;
}

void vfs_close(vfs_file_t f) {
    if (f >= 0 && files[f]) {
        fclose(files[f]);
        files[f] = 0;
    }
}

bool vfs_mkdir(const char *path) {
    char p[512];
    full(p, sizeof p, path);
    mkdir(p, 0755);
    struct stat st;
    return stat(p, &st) == 0 && S_ISDIR(st.st_mode);
}

bool vfs_opendir(const char *path) {
    full(dir_path, sizeof dir_path, path);
    dir = opendir(dir_path);
    return dir != 0;
}

bool vfs_readdir(vfs_dirent_t *e) {
    if (!dir)
        return false;
    for (;;) {
        struct dirent *d = readdir(dir);
        if (!d)
            return false;
        if (d->d_name[0] == '.')
            continue;
        char p[1024];
        snprintf(p, sizeof p, "%s/%s", dir_path, d->d_name);
        struct stat st;
        if (stat(p, &st))
            continue;
        snprintf(e->name, sizeof e->name, "%.95s", d->d_name);
        e->is_dir = S_ISDIR(st.st_mode);
        e->size = (uint32_t)st.st_size;
        return true;
    }
}

void vfs_closedir(void) {
    if (dir)
        closedir(dir);
    dir = 0;
}

int32_t vfs_load(const char *path, void *buf, uint32_t max) {
    const vfs_file_t f = vfs_open(path, false);
    if (f < 0)
        return -1;
    const int32_t n = vfs_read(f, buf, max);
    vfs_close(f);
    return n;
}
