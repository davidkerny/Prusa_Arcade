// Startup, clocks and the hardware safe state for the ZX Spectrum emulator on Prusa xBuddy
// (taken over from Doom for MK4).
#include "board.h"
#include "audio.h"
#include "fans.h"
#include "knob.h"

#include <string.h>

volatile uint32_t g_ms;
uint32_t SystemCoreClock = SYSCLK_HZ; // CMSIS name, TinyUSB reads it

// ---------------------------------------------------------------------------
// GPIO
// ---------------------------------------------------------------------------

void pin_setup(GPIO_TypeDef *port, unsigned pin, pin_mode_t mode, unsigned af) {
    const unsigned s2 = pin * 2;
    uint32_t moder = port->MODER & ~(3u << s2);
    uint32_t pupdr = port->PUPDR & ~(3u << s2);
    uint32_t otyper = port->OTYPER & ~(1u << pin);
    switch (mode) {
    case PIN_IN: break;
    case PIN_IN_PU: pupdr |= 1u << s2; break;
    case PIN_OUT: moder |= 1u << s2; break;
    case PIN_OUT_OD: moder |= 1u << s2; otyper |= 1u << pin; pupdr |= 1u << s2; break;
    case PIN_AF: moder |= 2u << s2; break;
    }
    if (mode == PIN_AF) {
        volatile uint32_t *afr = &port->AFR[pin >> 3];
        const unsigned s4 = (pin & 7) * 4;
        *afr = (*afr & ~(0xFu << s4)) | ((af & 0xF) << s4);
    }
    port->OSPEEDR |= 3u << s2; // very high speed
    port->OTYPER = otyper;
    port->PUPDR = pupdr;
    port->MODER = moder;
}

// ---------------------------------------------------------------------------
// Safe state: drive every power stage we know of to "off" before anything else.
// Same levels as Prusa's hwio_safe_state() / PIN_TABLE for xBuddy. The fans come
// right after the clock setup (fans.c): their polarity depends on the board's BOM id.
// ---------------------------------------------------------------------------

static void safe_out(GPIO_TypeDef *port, unsigned pin, bool level) {
    pin_write(port, pin, level); // set the level first, then switch to output: no glitch
    pin_setup(port, pin, PIN_OUT, 0);
}

static void board_safe_state(void) {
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

// ---------------------------------------------------------------------------
// Clocks: HSE 12 MHz, PLL M=6 N=168 P=2 Q=7 -> 168 MHz, APB1 /4, APB2 /2.
// Identical to Prusa's core_init.cpp.
// ---------------------------------------------------------------------------

static void clock_init(void) {
    RCC->APB1ENR |= RCC_APB1ENR_PWREN;
    PWR->CR |= PWR_CR_VOS; // voltage scale 1

    // Run from HSI while we reconfigure the PLL.
    RCC->CR |= RCC_CR_HSION;
    while (!(RCC->CR & RCC_CR_HSIRDY)) {}
    RCC->CFGR = (RCC->CFGR & ~RCC_CFGR_SW) | RCC_CFGR_SW_HSI;
    while ((RCC->CFGR & RCC_CFGR_SWS) != RCC_CFGR_SWS_HSI) {}
    RCC->CR &= ~RCC_CR_PLLON;
    while (RCC->CR & RCC_CR_PLLRDY) {}

    RCC->CR |= RCC_CR_HSEON;
    while (!(RCC->CR & RCC_CR_HSERDY)) {}

    RCC->PLLCFGR = (6u << RCC_PLLCFGR_PLLM_Pos) | (168u << RCC_PLLCFGR_PLLN_Pos) | (0u << RCC_PLLCFGR_PLLP_Pos) // P = 2
        | RCC_PLLCFGR_PLLSRC_HSE | (7u << RCC_PLLCFGR_PLLQ_Pos);
    RCC->CR |= RCC_CR_PLLON;
    while (!(RCC->CR & RCC_CR_PLLRDY)) {}

    FLASH->ACR = FLASH_ACR_LATENCY_5WS | FLASH_ACR_PRFTEN | FLASH_ACR_ICEN | FLASH_ACR_DCEN;
    RCC->CFGR = (RCC->CFGR & ~(RCC_CFGR_HPRE | RCC_CFGR_PPRE1 | RCC_CFGR_PPRE2))
        | RCC_CFGR_HPRE_DIV1 | RCC_CFGR_PPRE1_DIV4 | RCC_CFGR_PPRE2_DIV2;
    RCC->CFGR = (RCC->CFGR & ~RCC_CFGR_SW) | RCC_CFGR_SW_PLL;
    while ((RCC->CFGR & RCC_CFGR_SWS) != RCC_CFGR_SWS_PLL) {}
}

// ---------------------------------------------------------------------------
// Nozzle thermistor: PC0 = ADC1 channel 10, only read (fans.c runs the hotend fan
// while the nozzle is still hot). One conversion at a time, no interrupt, no DMA.
// ---------------------------------------------------------------------------

static bool adc_busy;

void nozzle_adc_init(void) {
    RCC->APB2ENR |= RCC_APB2ENR_ADC1EN;
    __DSB();
    GPIOC->PUPDR &= ~(3u << 0);  // PC0: no pull resistor
    GPIOC->MODER |= 3u << 0;     // analog mode, as in the official firmware
    ADC->CCR = ADC_CCR_ADCPRE_0; // ADC clock = PCLK2 / 4 = 21 MHz
    ADC1->CR1 = 0;               // 12 bit, one channel
    ADC1->CR2 = 0;
    ADC1->SMPR1 = 7u << ADC_SMPR1_SMP10_Pos; // longest sample time (480 cycles)
    ADC1->SQR1 = 0;              // one conversion per start
    ADC1->SQR3 = 10;             // channel 10 = PC0
    ADC1->CR2 = ADC_CR2_ADON;
    adc_busy = false;
}

bool nozzle_adc_read(uint16_t *raw) {
    bool got = false;
    if (adc_busy && (ADC1->SR & ADC_SR_EOC)) {
        *raw = (uint16_t)ADC1->DR; // reading DR clears EOC
        adc_busy = false;
        got = true;
    }
    if (!adc_busy) {
        ADC1->CR2 |= ADC_CR2_SWSTART;
        adc_busy = true;
    }
    return got;
}

// The bootloader can leave peripherals (USB, DMA, SPI, timers) running.
// Prusa's SystemInit force-resets them all; so do we. Backup domain is NOT reset.
static void reset_peripherals(void) {
    RCC->AHB1RSTR = 0xFFFFFFFFu;
    RCC->AHB1RSTR = 0;
    RCC->AHB2RSTR = 0xFFFFFFFFu;
    RCC->AHB2RSTR = 0;
    RCC->AHB3RSTR = 0xFFFFFFFFu;
    RCC->AHB3RSTR = 0;
    RCC->APB1RSTR = 0xFFFFFFFFu & ~RCC_APB1RSTR_PWRRST;
    RCC->APB1RSTR = 0;
    RCC->APB2RSTR = 0xFFFFFFFFu;
    RCC->APB2RSTR = 0;
}

void board_init(void) {
    __disable_irq();
    for (unsigned i = 0; i < 8; i++) {
        NVIC->ICER[i] = 0xFFFFFFFFu;
        NVIC->ICPR[i] = 0xFFFFFFFFu;
    }
    SysTick->CTRL = 0;

    reset_peripherals();

    RCC->AHB1ENR |= RCC_AHB1ENR_GPIOAEN | RCC_AHB1ENR_GPIOBEN | RCC_AHB1ENR_GPIOCEN | RCC_AHB1ENR_GPIODEN
        | RCC_AHB1ENR_GPIOEEN | RCC_AHB1ENR_GPIOFEN | RCC_AHB1ENR_GPIOGEN | RCC_AHB1ENR_DMA2EN | RCC_AHB1ENR_CCMDATARAMEN;
    __DSB();
    board_safe_state();

    clock_init();
    fans_init(); // print fan off, hotend fan only while the nozzle is hot

    SysTick->LOAD = SYSCLK_HZ / 1000 - 1;
    SysTick->VAL = 0;
    NVIC_SetPriority(SysTick_IRQn, 2);
    SysTick->CTRL = SysTick_CTRL_CLKSOURCE_Msk | SysTick_CTRL_TICKINT_Msk | SysTick_CTRL_ENABLE_Msk;
    __enable_irq();
}

void SysTick_Handler(void) {
    g_ms++;
    knob_tick_1ms();
    fans_tick_1ms();
    if ((g_ms & 63) == 0)
        board_kick_watchdog(); // also covers long engine init phases
}

void board_delay_ms(uint32_t ms) {
    const uint32_t start = g_ms;
    while (g_ms - start < ms) {
        board_kick_watchdog();
    }
}

void board_kick_watchdog(void) {
    // If the bootloader started the independent watchdog it can't be stopped:
    // keep reloading it. Without a running IWDG this write does nothing.
    IWDG->KR = 0xAAAA;
}

uint8_t board_xlcd_bom_id(void) {
    return DX_XLCD_OTP_VALID ? DX_XLCD_BOM_ID : 0;
}

void board_reboot(void) {
    __disable_irq();
    NVIC_SystemReset();
}

void board_reboot_to_bootloader(void) {
    // Same as the official firmware's M997: the bootloader then offers to flash
    // a .bbf from the USB stick, so going back to the official firmware is one click.
    __disable_irq();
    DX_FW_UPDATE_FLAG = DX_FW_UPDATE_REQUEST;
    __DSB();
    NVIC_SystemReset();
}

// ---------------------------------------------------------------------------
// Reset handler and vector table
// ---------------------------------------------------------------------------

extern uint32_t _estack, _sidata, _sdata, _edata, _sbss, _ebss, _sccm, _eccm;
extern void __libc_init_array(void);
extern int main(void);
extern void fatal_fault(const char *what) __attribute__((noreturn));

__attribute__((naked, noreturn)) void Reset_Handler(void) {
    __asm volatile(
        "ldr r0, =_estack \n"
        "msr msp, r0      \n"
        "b reset_c        \n");
}

__attribute__((noreturn, used)) void reset_c(void) {
    extern const uint32_t g_vectors[];
    SCB->VTOR = (uint32_t)g_vectors; // the bootloader points VTOR at the 0x00020200 alias
    SCB->CPACR |= (3u << 20) | (3u << 22); // FPU
    __DSB();
    __ISB();

    // CCM must be clocked before we can clear it.
    RCC->AHB1ENR |= RCC_AHB1ENR_CCMDATARAMEN;
    __DSB();

    memcpy(&_sdata, &_sidata, (size_t)((char *)&_edata - (char *)&_sdata));
    memset(&_sbss, 0, (size_t)((char *)&_ebss - (char *)&_sbss));
    memset(&_sccm, 0, (size_t)((char *)&_eccm - (char *)&_sccm));

    board_init();
    __libc_init_array();
    main();
    board_reboot_to_bootloader();
}

void HardFault_Handler(void) { fatal_fault("HardFault"); }
void MemManage_Handler(void) { fatal_fault("MemManage"); }
void BusFault_Handler(void) { fatal_fault("BusFault"); }
void UsageFault_Handler(void) { fatal_fault("UsageFault"); }
void Default_Handler(void) { fatal_fault("Unexpected IRQ"); }
void NMI_Handler(void) { fatal_fault("NMI"); }

void DMA2_Stream5_IRQHandler(void) __attribute__((weak, alias("Default_Handler")));
void DMA1_Stream1_IRQHandler(void) __attribute__((weak, alias("Default_Handler")));
void OTG_HS_IRQHandler(void) __attribute__((weak, alias("Default_Handler")));

#define V(x) (uint32_t)(x)
__attribute__((section(".isr_vector"), used, aligned(512))) const uint32_t g_vectors[16 + 91] = {
    [0] = V(&_estack),
    [1] = V(Reset_Handler),
    [2] = V(NMI_Handler),
    [3] = V(HardFault_Handler),
    [4] = V(MemManage_Handler),
    [5] = V(BusFault_Handler),
    [6] = V(UsageFault_Handler),
    [11] = V(Default_Handler), // SVC
    [12] = V(Default_Handler), // DebugMon
    [14] = V(Default_Handler), // PendSV
    [15] = V(SysTick_Handler),
    [16 ... 16 + 90] = V(Default_Handler),
    [16 + DMA2_Stream5_IRQn] = V(DMA2_Stream5_IRQHandler), // display
    [16 + DMA1_Stream1_IRQn] = V(DMA1_Stream1_IRQHandler), // speaker
    [16 + OTG_HS_IRQn] = V(OTG_HS_IRQHandler),             // USB host
};
