// prusa_quake PC test: the converted pak as the "USB stick", flash emulation.
#pragma once
#include <stdint.h>
uint32_t host_pak_open(const char *path);   // returns the pak size
extern uint64_t host_usb_bytes;
