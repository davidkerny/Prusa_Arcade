// vfs on the printer: FatFs on the USB flash drive (usb.c).
#include "vfs.h"

#include <string.h>

#include "ff.h"
#include "usb.h"

static FIL files[VFS_MAX_FILES];
static bool used[VFS_MAX_FILES];
static DIR dir;
static bool dir_open;

bool vfs_ready(void) { return usb_drive_ready(); }

vfs_file_t vfs_open(const char *path, bool write) {
    if (!usb_drive_ready())
        return -1;
    for (int i = 0; i < VFS_MAX_FILES; i++) {
        if (used[i])
            continue;
        const BYTE mode = write ? (FA_WRITE | FA_CREATE_ALWAYS) : FA_READ;
        if (f_open(&files[i], path, mode) != FR_OK)
            return -1;
        used[i] = true;
        return i;
    }
    return -1;
}

int32_t vfs_read(vfs_file_t f, void *buf, uint32_t n) {
    if (f < 0 || f >= VFS_MAX_FILES || !used[f])
        return -1;
    UINT got = 0;
    return f_read(&files[f], buf, n, &got) == FR_OK ? (int32_t)got : -1;
}

int32_t vfs_write(vfs_file_t f, const void *buf, uint32_t n) {
    if (f < 0 || f >= VFS_MAX_FILES || !used[f])
        return -1;
    UINT put = 0;
    return f_write(&files[f], buf, n, &put) == FR_OK ? (int32_t)put : -1;
}

bool vfs_seek(vfs_file_t f, uint32_t pos) {
    if (f < 0 || f >= VFS_MAX_FILES || !used[f])
        return false;
    return f_lseek(&files[f], pos) == FR_OK;
}

uint32_t vfs_size(vfs_file_t f) {
    if (f < 0 || f >= VFS_MAX_FILES || !used[f])
        return 0;
    return (uint32_t)f_size(&files[f]);
}

void vfs_close(vfs_file_t f) {
    if (f < 0 || f >= VFS_MAX_FILES || !used[f])
        return;
    f_close(&files[f]);
    used[f] = false;
}

bool vfs_mkdir(const char *path) {
    if (!usb_drive_ready())
        return false;
    const FRESULT r = f_mkdir(path);
    return r == FR_OK || r == FR_EXIST;
}

bool vfs_opendir(const char *path) {
    if (dir_open)
        vfs_closedir();
    if (!usb_drive_ready())
        return false;
    dir_open = f_opendir(&dir, path[0] ? path : "/") == FR_OK;
    return dir_open;
}

bool vfs_readdir(vfs_dirent_t *e) {
    if (!dir_open)
        return false;
    for (;;) {
        FILINFO fi;
        if (f_readdir(&dir, &fi) != FR_OK || fi.fname[0] == 0)
            return false;
        if (fi.fattrib & (AM_HID | AM_SYS))
            continue;
        strncpy(e->name, fi.fname, sizeof e->name - 1);
        e->name[sizeof e->name - 1] = 0;
        e->is_dir = (fi.fattrib & AM_DIR) != 0;
        e->size = (uint32_t)fi.fsize;
        return true;
    }
}

void vfs_closedir(void) {
    if (dir_open)
        f_closedir(&dir);
    dir_open = false;
}

int32_t vfs_load(const char *path, void *buf, uint32_t max) {
    const vfs_file_t f = vfs_open(path, false);
    if (f < 0)
        return -1;
    const int32_t n = vfs_read(f, buf, max);
    vfs_close(f);
    return n;
}
