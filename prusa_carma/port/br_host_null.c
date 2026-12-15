/*
 * BRender's loadable driver images (core/host/himage.c implements them for Windows and Linux
 * only): none on the printer, all drivers are linked in (_BrBeginHook). Used by the ARM probe
 * and the firmware.
 */
#include "brender.h"

#include <stddef.h>

void* HostImageLoad(char* name) {
    (void)name;
    return NULL;
}

void HostImageUnload(void* image) {
    (void)image;
}

void* HostImageLookupName(void* img, char* name, br_uint_32 hint) {
    (void)img;
    (void)name;
    (void)hint;
    return NULL;
}

void* HostImageLookupOrdinal(void* img, br_uint_32 ordinal) {
    (void)img;
    (void)ordinal;
    return NULL;
}
