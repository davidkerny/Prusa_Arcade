// PC test build helpers.
#pragma once
#include <stdint.h>
void host_video_drain(void);
void host_shot(const char *file);
void host_script(char **argv, int n); // host_plat.c
