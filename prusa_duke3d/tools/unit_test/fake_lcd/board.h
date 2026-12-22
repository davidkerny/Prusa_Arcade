// PC stand-in for platform/xbuddy/board.h, for lcd.c alone: its registers as plain structs, and
// a DMA that hands every transfer to fake_dma_sent() when lcd.c next looks at the DMA's flags.
// lcd.c keeps the data's address in a 32-bit register: link with -no-pie.
#pragma once
#include <stdbool.h>
#include <stdint.h>

typedef struct { volatile uint32_t CR1, CR2, SR, DR; } fake_spi_t;
typedef struct { volatile uint32_t CR, NDTR, PAR, M0AR, FCR; } fake_dma_stream_t;
typedef struct { volatile uint32_t HISR, HIFCR; } fake_dma_t;
typedef struct { volatile uint32_t APB2ENR; } fake_rcc_t;
extern fake_spi_t fake_spi6;
extern fake_dma_stream_t fake_dma2_stream5;
extern fake_rcc_t fake_rcc;
void fake_dma_sent(const uint8_t *data, uint32_t len);

#define SPI6 (&fake_spi6)
#define RCC (&fake_rcc)
#define DMA2_Stream5 (&fake_dma2_stream5)
#define DMA2 (fake_dma2())

#define RCC_APB2ENR_SPI6EN 1u
#define SPI_SR_TXE 1u
#define SPI_SR_BSY 2u
#define SPI_CR1_MSTR 1u
#define SPI_CR1_SSM 2u
#define SPI_CR1_SSI 4u
#define SPI_CR1_SPE 8u
#define SPI_CR1_BR_1 32u
#define SPI_CR1_BR 112u
#define SPI_CR2_TXDMAEN 1u
#define DMA_SxCR_EN 1u
#define DMA_SxCR_MINC 2u
#define DMA_SxCR_DIR_0 4u
#define DMA_SxCR_TCIE 8u
#define DMA_SxCR_PL_1 16u
#define DMA_SxCR_CHSEL_Pos 25
#define DMA_HISR_TCIF5 1u
#define DMA_HISR_TEIF5 2u
#define DMA_HIFCR_CTCIF5 1u
#define DMA_HIFCR_CHTIF5 2u
#define DMA_HIFCR_CTEIF5 4u
#define DMA_HIFCR_CDMEIF5 8u
#define DMA_HIFCR_CFEIF5 16u

static inline fake_dma_t *fake_dma2(void)
{
    static fake_dma_t dma = { DMA_HISR_TCIF5, 0 }; // a transfer is over as soon as lcd.c asks
    if (fake_dma2_stream5.CR & DMA_SxCR_EN) {
        fake_dma2_stream5.CR &= ~DMA_SxCR_EN;
        fake_dma_sent((const uint8_t *)(uintptr_t)fake_dma2_stream5.M0AR, fake_dma2_stream5.NDTR);
    }
    return &dma;
}

enum { DMA2_Stream5_IRQn };
#define __DSB() ((void)0)
#define NVIC_SetPriority(irq, prio) ((void)0)
#define NVIC_EnableIRQ(irq) ((void)0)

typedef struct { uint32_t ODR; } GPIO_TypeDef;
extern GPIO_TypeDef fake_gpio;
#define GPIOD (&fake_gpio)
#define GPIOG (&fake_gpio)
typedef enum { PIN_IN, PIN_IN_PU, PIN_OUT, PIN_OUT_OD, PIN_AF } pin_mode_t;
static inline void pin_setup(GPIO_TypeDef *port, unsigned pin, pin_mode_t mode, unsigned af) { (void)port; (void)pin; (void)mode; (void)af; }
static inline void pin_set(GPIO_TypeDef *port, unsigned pin) { (void)port; (void)pin; }
static inline void pin_clr(GPIO_TypeDef *port, unsigned pin) { (void)port; (void)pin; }
static inline void board_delay_ms(uint32_t ms) { (void)ms; }
static inline int board_xlcd_bom_id(void) { return 0; }
