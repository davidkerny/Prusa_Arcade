// Host stand-in for platform/xbuddy/board.h: just enough registers for audio.c.
#pragma once
#include <stdbool.h>
#include <stdint.h>

typedef struct { volatile uint32_t CR1, PSC, ARR, CCR1, CCMR1, CCER, EGR, CNT, DIER, SR; } TIM_TypeDef;
typedef struct { volatile uint32_t APB1ENR; } RCC_TypeDef;
typedef struct { volatile uint32_t BSRR; } GPIO_TypeDef;

extern TIM_TypeDef fake_tim2;
extern RCC_TypeDef fake_rcc;
extern GPIO_TypeDef fake_gpioa;
#define TIM2 (&fake_tim2)
#define RCC (&fake_rcc)
#define GPIOA (&fake_gpioa)

#define RCC_APB1ENR_TIM2EN 1u
#define TIM_CCMR1_OC1M_Pos 4
#define TIM_CCMR1_OC1PE 8u
#define TIM_CCER_CC1E 1u
#define TIM_EGR_UG 1u
#define TIM_CR1_CEN 1u
#define TIM_CR1_ARPE 0x80u

static inline void __disable_irq(void) {}
static inline void __enable_irq(void) {}
static inline void __DSB(void) {}

typedef enum { PIN_IN, PIN_IN_PU, PIN_OUT, PIN_OUT_OD, PIN_AF } pin_mode_t;
static inline void pin_setup(GPIO_TypeDef *p, unsigned pin, pin_mode_t m, unsigned af) { (void)p; (void)pin; (void)m; (void)af; }
static inline void pin_clr(GPIO_TypeDef *p, unsigned pin) { (void)p; (void)pin; }
