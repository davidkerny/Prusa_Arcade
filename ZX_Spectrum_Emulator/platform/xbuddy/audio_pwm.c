// Speaker: TIM2 (84 MHz) CH1 on PA0, ARR 2687 -> 31250 Hz carrier = one sample per period.
// DMA1 Stream1 Channel 3 (TIM2_UP) copies duty values into CCR1 from a circular buffer of
// two halves; the half/transfer-complete interrupt refills the half just played from the
// emulator's sound ring. An empty ring plays 0 (speaker off), never a constant level.
//
// The official firmware drives the same pin with the same timer for its beeps (PWM, 50 %
// duty at most); this never goes beyond that.
#include "audio.h"

#include "board.h"
#include "sound.h"

#define PWM_TOP 2687u // 84 MHz / 2688 = 31250 Hz
#define HALF  128u

static uint32_t dma_buf[2 * HALF];
static uint16_t duty[256];
static volatile bool running;

static void fill(uint32_t *dst) {
    uint8_t s[HALF];
    const uint32_t n = sound_pop(s, HALF);
    for (uint32_t i = 0; i < n; i++)
        dst[i] = duty[s[i]];
    for (uint32_t i = n; i < HALF; i++)
        dst[i] = 0;
}

void DMA1_Stream1_IRQHandler(void) {
    const uint32_t isr = DMA1->LISR;
    DMA1->LIFCR = DMA_LIFCR_CTCIF1 | DMA_LIFCR_CHTIF1 | DMA_LIFCR_CTEIF1 | DMA_LIFCR_CDMEIF1 | DMA_LIFCR_CFEIF1;
    if (isr & DMA_LISR_TEIF1) {
        audio_silence();
        return;
    }
    if (isr & DMA_LISR_HTIF1)
        fill(&dma_buf[0]);
    if (isr & DMA_LISR_TCIF1)
        fill(&dma_buf[HALF]);
}

void audio_init(void) {
    for (unsigned i = 0; i < 256; i++)
        duty[i] = (uint16_t)(i * ((PWM_TOP + 1) / 2) / 255); // 255 -> 50 %
    for (unsigned i = 0; i < 2 * HALF; i++)
        dma_buf[i] = 0;

    RCC->APB1ENR |= RCC_APB1ENR_TIM2EN;
    RCC->AHB1ENR |= RCC_AHB1ENR_DMA1EN | RCC_AHB1ENR_GPIOAEN;
    __DSB();

    TIM2->CR1 = 0;
    TIM2->PSC = 0;
    TIM2->ARR = PWM_TOP;
    TIM2->CCR1 = 0;
    TIM2->CCMR1 = (6u << TIM_CCMR1_OC1M_Pos) | TIM_CCMR1_OC1PE; // PWM mode 1, preload
    TIM2->CCER = TIM_CCER_CC1E;
    TIM2->DIER = TIM_DIER_UDE; // update -> DMA request
    TIM2->EGR = TIM_EGR_UG;

    DMA1_Stream1->CR = 0;
    while (DMA1_Stream1->CR & DMA_SxCR_EN) {}
    DMA1->LIFCR = DMA_LIFCR_CTCIF1 | DMA_LIFCR_CHTIF1 | DMA_LIFCR_CTEIF1 | DMA_LIFCR_CDMEIF1 | DMA_LIFCR_CFEIF1;
    DMA1_Stream1->PAR = (uint32_t)&TIM2->CCR1;
    DMA1_Stream1->M0AR = (uint32_t)dma_buf;
    DMA1_Stream1->NDTR = 2 * HALF;
    DMA1_Stream1->FCR = 0;
    DMA1_Stream1->CR = (3u << DMA_SxCR_CHSEL_Pos) | DMA_SxCR_MSIZE_1 | DMA_SxCR_PSIZE_1 // 32 bit
        | DMA_SxCR_MINC | DMA_SxCR_CIRC | DMA_SxCR_DIR_0 | DMA_SxCR_HTIE | DMA_SxCR_TCIE
        | DMA_SxCR_TEIE | DMA_SxCR_PL_1;
    NVIC_SetPriority(DMA1_Stream1_IRQn, 3);
    NVIC_EnableIRQ(DMA1_Stream1_IRQn);
    DMA1_Stream1->CR |= DMA_SxCR_EN;

    pin_clr(GPIOA, 0);
    pin_setup(GPIOA, 0, PIN_AF, 1); // TIM2_CH1
    TIM2->CR1 = TIM_CR1_ARPE | TIM_CR1_CEN;
    running = true;
}

void audio_silence(void) {
    NVIC_DisableIRQ(DMA1_Stream1_IRQn);
    TIM2->CR1 = 0;
    TIM2->CCR1 = 0;
    DMA1_Stream1->CR &= ~DMA_SxCR_EN;
    pin_clr(GPIOA, 0);
    pin_setup(GPIOA, 0, PIN_OUT, 0);
    running = false;
}
