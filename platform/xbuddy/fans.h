// Fans: the hotend (heatbreak) fan turns slowly, the print fan is off.
#pragma once

#include <stdbool.h>
#include <stdint.h>

void fans_init(void);        // board_init, before SysTick starts
void fans_tick_1ms(void);    // from SysTick: software PWM of the heatbreak fan
void fans_fault(void);       // error screen: stop the PWM, heatbreak fan full on, print fan off
const char *fans_describe(void); // for the log, e.g. "BOM 37, normal"

// xBuddy BOM id from the MCU's one-time-programmable area (read only).
// 0 when the OTP holds none (blank, or an old layout): the official firmware does the same.
uint8_t board_bom_id(void);
