// Minimal file API. Implemented with FatFs on the printer (USB flash drive) and with
// stdio on the PC test build. Paths use '/', relative to the drive root.
#pragma once

#include <stdbool.h>
#include <stdint.h>

#define VFS_MAX_FILES 3
#define VFS_NAME_MAX  96

typedef int vfs_file_t; // < 0 = invalid

bool vfs_ready(void); // a drive is mounted

vfs_file_t vfs_open(const char *path, bool write); // write = create / truncate
int32_t vfs_read(vfs_file_t f, void *buf, uint32_t n);  // bytes read, < 0 on error
int32_t vfs_write(vfs_file_t f, const void *buf, uint32_t n);
bool vfs_seek(vfs_file_t f, uint32_t pos);
uint32_t vfs_size(vfs_file_t f);
void vfs_close(vfs_file_t f);
bool vfs_mkdir(const char *path); // true if it exists afterwards

typedef struct {
    char name[VFS_NAME_MAX];
    bool is_dir;
    uint32_t size;
} vfs_dirent_t;

// One directory listing at a time.
bool vfs_opendir(const char *path);
bool vfs_readdir(vfs_dirent_t *e); // false at the end
void vfs_closedir(void);

// Whole small file into buf; returns bytes read or -1.
int32_t vfs_load(const char *path, void *buf, uint32_t max);
