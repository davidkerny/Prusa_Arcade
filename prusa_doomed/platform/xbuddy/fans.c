// Fans, as on an idle printer with the official firmware.
//
// xBuddy (MK3.5, MK3.9, MK4, MK4S, CORE One, CORE One L): the print fan is off and the
// hotend (heatbreak) fan only runs while the nozzle is still hot, e.g. right after a
// print. Left alone, the fan outputs float and both fans may run at full speed.
//
// While hot, the hotend fan runs at 50 % (after 1 s at full speed to start it): a 50 %
// square wave is the same with either fan polarity, so the fan runs while the nozzle is
// hot even if the BOM rule guessed the polarity wrong (then the fans would also run at
// full speed when cold, which is loud but harmless and easy to notice).
//
// Facts from Prusa-Firmware-Buddy (hwio_pindef.h, hw_configuration.cpp,
// heatbreak_regulator.cpp, Configuration_MK4.h, thermistor_55.h, thermistor_2005.h):
//   - PE9 = heatbreak fan, PE11 = print fan, push-pull outputs, on every xBuddy printer.
//   - xBuddy boards with BOM id < 37 invert both fan signals (otp.h).
//   - The heatbreak fan holds the heatbreak at 36 C and is never switched off while the
//     nozzle is above 45 C. Below that, with the heaters off, it stands still.
//   - Nozzle thermistor on PC0: 100k NTC with a 1k pull-up on all of these printers,
//     10-bit ADC 993 at 50 C and 1003 at 40 C in both tables (55 and 2005).
//
// XLBuddy (XL): the hotend and print fans sit on the toolheads (Dwarf boards with their
// own MCU, behind RS485), which this firmware never talks to. The only fan output on the
// XLBuddy is the CPU fan of the XLS (PD14); the official firmware starts it above 65 C
// and stops it below 55 C, board.c keeps it off. Nothing to do here.
//
// Only reads: the OTP area and the ADC can't change anything, nothing here writes flash.
#include "fans.h"

#include "board.h"
#include "otp.h"

#if XB_XL

void fans_init(void) {}
void fans_tick_1ms(void) {}
void fans_fault(void) {}
bool fans_nozzle_hot(void) { return false; }
const char *fans_describe(void) { return "on the toolheads, left alone"; }

#else

// 12-bit ADC values (the tables above are 10 bit, so x4). Lower = hotter.
#define NOZZLE_HOT_RAW  3992u // about 45 C: fan on, the official firmware's limit
#define NOZZLE_COLD_RAW 4012u // about 40 C: fan off again
#define SAMPLE_MS       10    // one ADC sample every 10 ms,
#define SAMPLES         16    // the fan follows the average of 16
#define PWM_STEPS       50    // software PWM in 1 ms steps (20 Hz), as the official firmware
#define HOT_DUTY        25    // 25 of 50 steps = 50 %
#define KICK_MS         1000  // full speed first, so the fan starts from standstill

static bool inverted;
static volatile bool watching; // false after fans_fault()
static bool hot;
static uint32_t sum;
static uint8_t count;
static uint16_t kick;  // ms of full speed left
static uint8_t phase;  // PWM step

static void fan_write(unsigned pin, bool on) {
    pin_write(GPIOE, pin, on != inverted);
}

void fans_init(void) {
    inverted = bom_inverted_fans(board_bom_id());
    // Set the levels first, then make the pins outputs: no glitch.
    fan_write(11, false); // print fan off
    fan_write(9, false);  // hotend fan off until the nozzle has been measured (~0.2 s)
    pin_setup(GPIOE, 11, PIN_OUT, 0);
    pin_setup(GPIOE, 9, PIN_OUT, 0);
    nozzle_adc_init();
    hot = false;
    sum = 0;
    count = 0;
    kick = 0;
    phase = 0;
    watching = true;
}

static void sample_nozzle(void) {
    uint16_t raw;
    if (!nozzle_adc_read(&raw)) return;
    sum += raw;
    if (++count < SAMPLES) return;
    const uint32_t avg = sum / SAMPLES;
    sum = 0;
    count = 0;
    if (avg <= NOZZLE_HOT_RAW) {
        if (!hot) kick = KICK_MS;
        hot = true;
    } else if (avg >= NOZZLE_COLD_RAW) {
        hot = false;
    }
}

void fans_tick_1ms(void) {
    if (!watching) return;
    if (g_ms % SAMPLE_MS == 0) sample_nozzle();
    bool on = false;
    if (hot) {
        if (kick) {
            kick--;
            on = true;
        } else {
            on = phase < HOT_DUTY;
        }
    }
    if (++phase >= PWM_STEPS) phase = 0;
    fan_write(9, on);
}

bool fans_nozzle_hot(void) { return hot; }

void fans_fault(void) {
    // Fixed levels: the error screen may run without SysTick (HardFault), so the
    // nozzle isn't watched any more. Hotend fan on to be safe, print fan off.
    watching = false;
    fan_write(9, true);
    fan_write(11, false);
}

const char *fans_describe(void) { return inverted ? "inverted signals" : "normal signals"; }

#endif // XB_XL
