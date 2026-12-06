// Fans as on an idle printer: print fan off, hotend fan only while the nozzle is hot.
// On the XL these fans are on the toolheads and the calls do nothing (fans.c).
#pragma once

#include <stdbool.h>
#include <stdint.h>

void fans_init(void);        // board_init, before SysTick starts
void fans_tick_1ms(void);    // from SysTick: watches the nozzle, switches the hotend fan
void fans_fault(void);       // error screen: hotend fan full on, print fan off
bool fans_nozzle_hot(void);  // nozzle above ~45 C (hotend fan running)
const char *fans_describe(void); // for the log, e.g. "normal signals"
