// PC stand-in for platform/xbuddy/board.h: GPIO ports are plain structs, g_ms is a
// variable the test advances.
#pragma once
#include <stdbool.h>
#include <stdint.h>

typedef struct { uint32_t IDR, ODR; uint32_t MODER; } GPIO_TypeDef;
extern GPIO_TypeDef fake_gpiod, fake_gpioe, fake_gpiog;
#define GPIOD (&fake_gpiod)
#define GPIOE (&fake_gpioe)
#define GPIOG (&fake_gpiog)

extern volatile uint32_t g_ms;

typedef enum { PIN_IN, PIN_IN_PU, PIN_OUT, PIN_OUT_OD, PIN_AF } pin_mode_t;
static inline void pin_setup(GPIO_TypeDef *port, unsigned pin, pin_mode_t mode, unsigned af) {
    (void)af;
    if (mode == PIN_OUT) port->MODER |= 1u << pin;
}
static inline void pin_write(GPIO_TypeDef *port, unsigned pin, bool v) {
    if (v) port->ODR |= 1u << pin; else port->ODR &= ~(1u << pin);
}
static inline bool pin_read(GPIO_TypeDef *port, unsigned pin) { return (port->IDR >> pin) & 1u; }

// Called from SysTick every millisecond (input sampling).
void input_tick_1ms(void);

// fans.c reads the OTP block from here (-DOTP_BASE=fake_otp)
extern uint8_t fake_otp[64];

// Nozzle thermistor: the test sets fake_nozzle_raw (12-bit ADC, lower = hotter).
extern uint16_t fake_nozzle_raw;
extern int fake_adc_inits;
static inline void nozzle_adc_init(void) { fake_adc_inits++; }
static inline bool nozzle_adc_read(uint16_t *raw) { *raw = fake_nozzle_raw; return true; }
