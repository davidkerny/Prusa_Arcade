// The board's BOM id from the MCU's one-time-programmable (OTP) area, and what follows
// from it. Read only: reading the OTP area changes nothing, nothing here writes flash.
//
// Facts from Prusa-Firmware-Buddy (src/common/otp*, src/hw/xbuddy/hw_configuration.cpp,
// src/hw/xl/hw_configuration.cpp, src/common/hwio_XLBuddy.cpp).
#pragma once

#include <stdbool.h>
#include <stdint.h>

// BOM id: byte 3 of the OTP block at 0x1FFF7800 for OTP layouts v2..v5; byte 0 is the
// layout version (0xFF = blank). Blank and v0/v1 have no BOM id: 0, as Prusa's
// otp_get_bom_id().value_or(0). A newer layout than this code knows: 255 (a new board).
uint8_t board_bom_id(void);

// xBuddy (MK3.5, MK3.9, MK4, MK4S, CORE One, CORE One L): BOM < 37 inverts both fan
// signals (has_inverted_fans()).
static inline bool bom_inverted_fans(uint8_t bom) { return bom < 37; }

// XLBuddy (XL): BOM 9+ and BOM 4 moved the buzzer to PA0 (TIM2 CH1) and X/Y STEP to
// PD7/PD5. Older boards: buzzer on PD5 (no timer channel there), X/Y STEP on PA0/PA3
// (has_alternative_board_pinout()).
static inline bool bom_xl_alt_pinout(uint8_t bom) { return bom >= 9 || bom == 4; }

// XLBuddy: BOM 9+ shares the display SPI with the side LED strip through a mux whose
// selector is PE9; older boards drive the strip from SPI4 (has_shared_side_led_spi()).
static inline bool bom_xl_led_mux(uint8_t bom) { return bom >= 9; }
