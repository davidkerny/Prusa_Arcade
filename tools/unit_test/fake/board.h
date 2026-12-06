// PC stand-in for platform/xbuddy/board.h: GPIO ports are plain structs, g_ms is a
// variable the test advances.
#pragma once
#include <stdbool.h>
#include <stdint.h>

#ifndef XB_XL
#define XB_XL 0
#endif

// MODER: bit n = pin n is an output; TOUCHED: bit n = pin n was written or set up at all.
typedef struct { uint32_t IDR, ODR; uint32_t MODER; uint32_t TOUCHED; } GPIO_TypeDef;
extern GPIO_TypeDef fake_gpioa, fake_gpiob, fake_gpioc, fake_gpiod, fake_gpioe, fake_gpiof, fake_gpiog;
#define GPIOA (&fake_gpioa)
#define GPIOB (&fake_gpiob)
#define GPIOC (&fake_gpioc)
#define GPIOD (&fake_gpiod)
#define GPIOE (&fake_gpioe)
#define GPIOF (&fake_gpiof)
#define GPIOG (&fake_gpiog)

extern volatile uint32_t g_ms;

typedef enum { PIN_IN, PIN_IN_PU, PIN_OUT, PIN_OUT_OD, PIN_AF } pin_mode_t;
static inline void pin_setup(GPIO_TypeDef *port, unsigned pin, pin_mode_t mode, unsigned af) {
    (void)af;
    port->TOUCHED |= 1u << pin;
    if (mode == PIN_OUT) port->MODER |= 1u << pin; else port->MODER &= ~(1u << pin);
}
static inline void pin_write(GPIO_TypeDef *port, unsigned pin, bool v) {
    port->TOUCHED |= 1u << pin;
    if (v) port->ODR |= 1u << pin; else port->ODR &= ~(1u << pin);
}
static inline bool pin_read(GPIO_TypeDef *port, unsigned pin) { return (port->IDR >> pin) & 1u; }

// Called from SysTick every millisecond (input sampling).
void input_tick_1ms(void);

// otp.c reads the OTP block from here (-DOTP_BASE=fake_otp)
extern uint8_t fake_otp[64];

// Nozzle thermistor: the test sets fake_nozzle_raw (12-bit ADC, lower = hotter).
extern uint16_t fake_nozzle_raw;
extern int fake_adc_inits;
static inline void nozzle_adc_init(void) { fake_adc_inits++; }
static inline bool nozzle_adc_read(uint16_t *raw) { *raw = fake_nozzle_raw; return true; }
