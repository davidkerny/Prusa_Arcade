/*
 prusa_quake: SPI5 for xflash.c (pins and mode as the official firmware: PF7 SCK, PF8 MISO,
 PF9 MOSI AF5, PF2 CS, mode 0, APB2/2). Polled, no DMA. -xflash builds only.
 Copyright (C) 2026 prusa_quake. GPL v3.
 */
#include "xflash_hal.h"
#include "stm32f4xx.h"
#include "board.h"

extern volatile uint32_t g_ms;

static void af5(int pin)
{
    GPIOF->MODER = (GPIOF->MODER & ~(3u << (2 * pin))) | (2u << (2 * pin));
    GPIOF->OSPEEDR |= 3u << (2 * pin);
    volatile uint32_t *afr = &GPIOF->AFR[pin >> 3];
    *afr = (*afr & ~(15u << (4 * (pin & 7)))) | (5u << (4 * (pin & 7)));
}

void xfh_init(void)
{
    RCC->AHB1ENR |= RCC_AHB1ENR_GPIOFEN;
    RCC->APB2ENR |= RCC_APB2ENR_SPI5EN;
    (void) RCC->APB2ENR;
    GPIOF->BSRR = 1u << 2;   // CS high
    GPIOF->MODER = (GPIOF->MODER & ~(3u << 4)) | (1u << 4);
    GPIOF->OSPEEDR |= 3u << 4;
    af5(7);
    af5(8);
    af5(9);
    SPI5->CR1 = 0;
    SPI5->CR2 = 0;
    SPI5->CR1 = SPI_CR1_MSTR | SPI_CR1_SSM | SPI_CR1_SSI;   // mode 0, 8 bit, f/2
    SPI5->CR1 |= SPI_CR1_SPE;
}

void xfh_cs(int low)
{
    while (SPI5->SR & SPI_SR_BSY)
        ;
    GPIOF->BSRR = low ? 1u << (2 + 16) : 1u << 2;
}

uint8_t xfh_xfer(uint8_t out)
{
    while (!(SPI5->SR & SPI_SR_TXE))
        ;
    *(volatile uint8_t *) &SPI5->DR = out;
    while (!(SPI5->SR & SPI_SR_RXNE))
        ;
    return *(volatile uint8_t *) &SPI5->DR;
}

void xfh_kick(void)
{
    board_kick_watchdog();
}

uint32_t xfh_ms(void)
{
    return g_ms;
}
