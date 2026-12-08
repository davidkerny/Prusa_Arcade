// prusa_duke3d: next-hack's gamepad keys, filled from the knob/touch (xBuddy) or a script (host).
#ifndef PORT_KEYBOARD_H
#define PORT_KEYBOARD_H
#include <stdint.h>
void initKeyboard(void);
void getKeys(uint16_t *keys);
void getAnalogInput(int32_t *lx, int32_t *ly, int32_t *rx, int32_t *ry);
#endif
