// The hardware safe state for Doom on Prusa xBuddy / XLBuddy: every power stage this
// firmware knows of driven to "off" (board_init, before anything else; again on the error
// screen). Same levels as Prusa's hwio_safe_state() / PIN_TABLE (hwio_pindef*.h). Pins not
// listed stay as the reset left them (inputs), as during the official firmware's own start.
// The PC unit test runs this file against fake GPIO ports and checks every pin.
#include "board.h"
#include "otp.h"

static void safe_out(GPIO_TypeDef *port, unsigned pin, bool level) {
    pin_write(port, pin, level); // set the level first, then switch to output: no glitch
    pin_setup(port, pin, PIN_OUT, 0);
}

#if XB_XL

// XLBuddy (hwio_pindef_XL.h, hwio_XLBuddy.cpp). The heaters, hotend and print fans are
// on the toolheads (Dwarf) and the modular bed, each with its own MCU behind RS485:
// this firmware never talks to them. Without Modbus traffic they reset themselves after
// 30 s (MODBUS_WATCHDOG_TIMEOUT, src/puppy/*/PuppyConfig.hpp) and stay with heaters off
// until the official firmware is back, the same as during a firmware update.
// The expander lines (toolhead resets, fan power), the splitter's 5 V, RS485, USB and
// ESP pins are not touched.
void board_safe_state(void) {
    const uint8_t bom = board_bom_id();
    safe_out(GPIOB, 9, true);   // X/Y stepper enable (active low) -> disabled
    safe_out(GPIOB, 8, true);   // Z stepper enable -> disabled
    safe_out(GPIOG, 15, true);  // TMC chip selects inactive (X, Y, Z)
    safe_out(GPIOB, 5, true);
    safe_out(GPIOG, 10, true);
    safe_out(GPIOD, 3, false);  // Z STEP low
    safe_out(GPIOD, 1, false);  // E STEP (to the toolheads) low
    if (bom_xl_alt_pinout(bom)) {
        safe_out(GPIOD, 7, false); // X STEP
        safe_out(GPIOD, 5, false); // Y STEP
        safe_out(GPIOA, 0, false); // buzzer, audio.c hands it to TIM2
    } else {
        safe_out(GPIOA, 0, false); // X STEP: never the buzzer on these boards
        safe_out(GPIOA, 3, false); // Y STEP
        safe_out(GPIOD, 5, false); // buzzer, audio.c toggles it
    }
    if (bom_xl_led_mux(bom))
        safe_out(GPIOE, 9, false); // LED mux selector "A77": the front LEDs, never the side strip
    else
        safe_out(GPIOE, 6, false); // side strip data (SPI4 MOSI on these boards): idle low
    safe_out(GPIOD, 14, false); // CPU fan (XLS) off, as the official firmware below 55 C
}

#else

// xBuddy (hwio_pindef.h). The fans come right after the clock setup (fans.c): their
// polarity depends on the board's BOM id.
void board_safe_state(void) {
    safe_out(GPIOB, 1, false);  // hotend heater (TIM3_CH4) off
    safe_out(GPIOB, 0, false);  // bed heater (TIM3_CH3) off
    safe_out(GPIOG, 10, false); // HEATER_ENABLE off
    safe_out(GPIOB, 9, true);   // X/Y stepper enable (active low) -> disabled
    safe_out(GPIOB, 8, true);   // Z stepper enable -> disabled
    safe_out(GPIOD, 10, true);  // E stepper enable -> disabled
    safe_out(GPIOG, 15, true);  // TMC chip selects inactive (X, Y, Z, E)
    safe_out(GPIOB, 5, true);
    safe_out(GPIOF, 15, true);
    safe_out(GPIOF, 12, true);
    safe_out(GPIOG, 2, false);  // xBuddy extension (CORE One) power off
}

#endif // XB_XL

const char *board_describe(void) {
    // "XLBuddy, BOM 9" without printf
    static char s[20];
    const char *name = XB_XL ? "XLBuddy, BOM " : "xBuddy, BOM ";
    const uint8_t bom = board_bom_id();
    char *p = s;
    while (*name) *p++ = *name++;
    if (bom >= 100) *p++ = (char)('0' + bom / 100);
    if (bom >= 10) *p++ = (char)('0' + bom / 10 % 10);
    *p++ = (char)('0' + bom % 10);
    *p = 0;
    return s;
}
