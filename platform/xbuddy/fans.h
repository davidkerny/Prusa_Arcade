// Fans as on an idle printer: print fan off, hotend fan only while the nozzle is hot.
#pragma once

#include <stdbool.h>
#include <stdint.h>

void fans_init(void);        // board_init, before SysTick starts
void fans_tick_1ms(void);    // from SysTick: watches the nozzle, switches the hotend fan
void fans_fault(void);       // error screen: hotend fan full on, print fan off
bool fans_nozzle_hot(void);  // nozzle above ~45 C (hotend fan running)
const char *fans_describe(void); // for the log, e.g. "BOM 37, normal"

// xBuddy BOM id from the MCU's one-time-programmable area (read only).
// 0 when the OTP holds none (blank, or an old layout): the official firmware does the same.
uint8_t board_bom_id(void);
