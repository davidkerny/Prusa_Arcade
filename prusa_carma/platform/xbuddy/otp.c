// Board BOM id from the OTP area (see otp.h). Only reads.
#include "otp.h"

#include "board.h" // the PC unit test declares its fake OTP block there

#ifndef OTP_BASE
#define OTP_BASE 0x1FFF7800u // FLASH_OTP_BASE (the PC unit test points it elsewhere)
#endif

uint8_t board_bom_id(void) {
    const volatile uint8_t *otp = (const volatile uint8_t *)OTP_BASE;
    const uint8_t version = otp[0];
    if (version >= 2 && version <= 5) return otp[3];
    if (version == 0xFF || version <= 1) return 0;
    return 255; // a layout newer than this code knows: a new board
}
