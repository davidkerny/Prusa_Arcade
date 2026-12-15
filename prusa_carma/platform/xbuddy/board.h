// Board support for Doom on Prusa printers with an xBuddy or XLBuddy board.
//
//   XB_XL=0 (default): xBuddy  -> MK3.5, MK3.9, MK4, MK4S, CORE One, CORE One L
//   XB_XL=1:           XLBuddy -> XL (one or more toolheads)
// Both are STM32F427ZI boards behind the same Prusa bootloader with the same xLCD
// (display, touch, knob, status LEDs, speaker): only the safe state, the buzzer pin of
// older XL boards and the fans differ (board.c, audio.c, fans.c).
//
// Pin facts come from Prusa-Firmware-Buddy (hwio_pindef*.h, peripherals.hpp, hal_msp.cpp).
// Rules this firmware follows so the official firmware finds everything as it left it:
//   - never touches I2C1 or I2C2 (config EEPROM, USB-C controller, I/O expanders),
//   - never touches SPI5 (external W25X flash),
//   - never writes GT911 configuration registers (0x8040..0x8100),
//   - never writes backup SRAM or the bootloader's DXRAM (except the update flag on "quit"),
//   - never erases or writes internal flash (the bootloader does all flashing),
//   - keeps heaters off and stepper drivers disabled for the whole session,
//   - XL: never talks to the toolheads or the modular bed (RS485 "puppies"),
//   - only reads the OTP area (board BOM id) and, on the xBuddy, the nozzle thermistor
//     (ADC, so the hotend fan runs while the nozzle is still hot),
//   - xBuddy: uses the USB-A port only as a host for a mouse and a keyboard (usb.c: no
//     mass storage, the port off for good on over-current).
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "stm32f427xx.h"

#ifndef XB_XL
#define XB_XL 0
#endif

#define SYSCLK_HZ 168000000u
#define APB1_HZ   42000000u
#define APB2_HZ   84000000u

// Bootloader data exchange area (first 100 bytes of SRAM), read-only for us
// except DX_FW_UPDATE_FLAG which "quit to bootloader" sets, just like M997 does.
#define DXRAM_BASE           0x20000000u
#define DX_FW_UPDATE_FLAG    (*(volatile uint8_t *)(DXRAM_BASE + 0))
#define DX_XLCD_OTP_VALID    (*(volatile uint8_t *)(DXRAM_BASE + 27))
#define DX_XLCD_BOM_ID       (*(volatile uint8_t *)(DXRAM_BASE + 31))
#define DX_FW_UPDATE_REQUEST 0xAA

// Milliseconds since boot, incremented by SysTick.
extern volatile uint32_t g_ms;

void board_init(void);          // clocks, safe pin states, SysTick
void board_safe_state(void);    // heaters off, steppers disabled; idempotent (error screen)
const char *board_describe(void); // for the log, e.g. "XLBuddy, BOM 9"
void board_delay_ms(uint32_t ms);
void board_kick_watchdog(void); // harmless if the IWDG isn't running
void board_reboot_to_bootloader(void) __attribute__((noreturn));
void board_reboot(void) __attribute__((noreturn));

// xLCD BOM id as read by the bootloader from the display's 1-wire EEPROM, 0 if unknown.
uint8_t board_xlcd_bom_id(void);

// GPIO helpers
typedef enum { PIN_IN, PIN_IN_PU, PIN_OUT, PIN_OUT_OD, PIN_AF } pin_mode_t;
void pin_setup(GPIO_TypeDef *port, unsigned pin, pin_mode_t mode, unsigned af);
static inline void pin_set(GPIO_TypeDef *port, unsigned pin) { port->BSRR = 1u << pin; }
static inline void pin_clr(GPIO_TypeDef *port, unsigned pin) { port->BSRR = 1u << (pin + 16); }
static inline void pin_write(GPIO_TypeDef *port, unsigned pin, bool v) { if (v) pin_set(port, pin); else pin_clr(port, pin); }
static inline bool pin_read(GPIO_TypeDef *port, unsigned pin) { return (port->IDR >> pin) & 1u; }

// Called from SysTick every millisecond (input sampling).
void input_tick_1ms(void);

// xBuddy only: nozzle thermistor, PC0 = ADC1 channel 10, read only (fans.c uses it).
void nozzle_adc_init(void);
// Non-blocking: true when a new 12-bit sample is in *raw (lower = hotter, 4095 = cold or
// unplugged); each call also starts the next conversion.
bool nozzle_adc_read(uint16_t *raw);
