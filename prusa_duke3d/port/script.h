// prusa_duke3d: scripted test runs (port/script.c)
#ifndef SCRIPT_H
#define SCRIPT_H
#include <stdint.h>
void script_load(char *text);                       // modifies text
int script_frame(const uint8_t *fb, const uint8_t *pal); // per frame; 1 = end of script (pal as xb_frame)
uint16_t script_keys(void);
int32_t script_turn(void);                          // the knob's turn this frame (65536 = 360 degrees, + = left)
unsigned script_frame_no(void);
void *script_mem(uint32_t size);                    // the platform's
void script_write_file(const char *name, const void *data, uint32_t len); // the platform's
#endif
