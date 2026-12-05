// Fans: the hotend (heatbreak) fan turns slowly, like on an idle printer; the print fan
// is off. Without this the fan outputs float and both fans may run at full speed.
//
// Facts from Prusa-Firmware-Buddy (hwio_pindef.h, fanctl/, hw_configuration.cpp, otp/):
//   - PE9 = heatbreak fan PWM, PE11 = print fan PWM, push-pull outputs, on every xBuddy
//     printer (MK3.5, MK3.9, MK4, MK4S, CORE One, CORE One L).
//   - The official firmware drives them with a software PWM from a 1 kHz tick, 50 steps
//     (20 Hz), with a random phase for small duty cycles (CFanCtlPWM).
//   - xBuddy boards with BOM id < 37 invert both fan signals (has_inverted_fans()).
//   - The BOM id is byte 3 of the OTP block at 0x1FFF7800 for OTP layouts v2..v5;
//     byte 0 is the layout version (0xFF = blank). v0/v1 have no BOM id: 0 is used.
// Only reads: the OTP area can't be changed by a read, and nothing here writes flash.
#include "fans.h"

#include "board.h"

#ifndef OTP_BASE
#define OTP_BASE      0x1FFF7800u // FLASH_OTP_BASE (the PC unit test points it elsewhere)
#endif
#define PWM_STEPS     50    // 1 kHz / 50 = 20 Hz, like the official firmware
#define HEATBREAK_PWM 20    // of 50 = 40 %: turns slowly but surely
#define KICK_MS       1500  // full speed first, so the fan starts for sure

static bool inverted;
static volatile bool pwm_on;
static uint8_t bom;
static uint8_t cnt, pha, val;
static uint32_t lfsr = 0x1234567u;

uint8_t board_bom_id(void) {
    const volatile uint8_t *otp = (const volatile uint8_t *)OTP_BASE;
    const uint8_t version = otp[0];
    if (version >= 2 && version <= 5) return otp[3];
    if (version == 0xFF || version <= 1) return 0;
    return 255; // a layout newer than this code knows: a new board, not inverted
}

static void fan_write(unsigned pin, bool on) {
    pin_write(GPIOE, pin, on != inverted);
}

void fans_init(void) {
    bom = board_bom_id();
    inverted = bom < 37;
    // Set the levels first, then make the pins outputs: no glitch.
    fan_write(11, false); // print fan off
    fan_write(9, true);   // heatbreak fan on (kick)
    pin_setup(GPIOE, 11, PIN_OUT, 0);
    pin_setup(GPIOE, 9, PIN_OUT, 0);
    cnt = 0;
    pha = 0;
    val = PWM_STEPS;
    pwm_on = true;
}

void fans_tick_1ms(void) {
    if (!pwm_on) return;
    const bool on = cnt >= pha && cnt < pha + val;
    if (++cnt >= PWM_STEPS) {
        cnt = 0;
        val = g_ms < KICK_MS ? PWM_STEPS : HEATBREAK_PWM;
        // Random start of the pulse in each period (as the official firmware does
        // for small duty cycles): a fixed 20 Hz pattern would hum.
        lfsr ^= lfsr << 13;
        lfsr ^= lfsr >> 17;
        lfsr ^= lfsr << 5;
        pha = val < PWM_STEPS ? (uint8_t)(lfsr % (uint32_t)(PWM_STEPS - val + 1)) : 0;
    }
    fan_write(9, on);
}

void fans_fault(void) {
    // Fixed levels: the error screen may run without SysTick (HardFault).
    pwm_on = false;
    fan_write(9, true);
    fan_write(11, false);
}

const char *fans_describe(void) {
    static char s[24];
    // "BOM nnn, inverted" without printf
    const char *t = inverted ? ", inverted" : ", normal";
    char *p = s;
    const char *h = "BOM ";
    while (*h) *p++ = *h++;
    if (bom >= 100) *p++ = (char)('0' + bom / 100);
    if (bom >= 10) *p++ = (char)('0' + bom / 10 % 10);
    *p++ = (char)('0' + bom % 10);
    while (*t) *p++ = *t++;
    *p = 0;
    return s;
}
