// ILI9488 driver for xBuddy: SPI6 (PG13 SCK, PG14 MOSI, PG12 MISO, AF5) at APB2/2 = 42 MHz,
// TX DMA on DMA2 Stream5 Channel 1. PD15 = D/C, PD11 = LCD/LED-strip selector (low = LCD),
// PG4 = reset (shared with the GT911 touch controller).
//
// The Prusa bootloader has already reset and initialised the panel, so, like the official
// firmware does when it runs behind the bootloader, we only set MADCTL, COLMOD, inversion
// and the backlight. No hardware reset, so the touch controller keeps its I2C address.
#include "lcd.h"

#include "board.h"
#include "font5x7.h"

#define DC_PORT GPIOD
#define DC_PIN  15
#define SEL_PORT GPIOD
#define SEL_PIN  11

static volatile bool dma_busy;
static void (*volatile dma_done_cb)(void); // one-shot, set by lcd_write_bytes_dma_cb

// The transfer is over: clear the stream, then run the callback (which may start the next).
static void dma_finished(void) {
    DMA2->HIFCR = DMA_HIFCR_CTCIF5 | DMA_HIFCR_CHTIF5 | DMA_HIFCR_CTEIF5 | DMA_HIFCR_CDMEIF5 | DMA_HIFCR_CFEIF5;
    DMA2_Stream5->CR &= ~DMA_SxCR_EN;
    dma_busy = false;
    void (*cb)(void) = dma_done_cb;
    dma_done_cb = 0;
    if (cb)
        cb();
}

static void spi_wait_idle(void) {
    while (!(SPI6->SR & SPI_SR_TXE)) {}
    while (SPI6->SR & SPI_SR_BSY) {}
}

static void spi_byte(uint8_t b) {
    while (!(SPI6->SR & SPI_SR_TXE)) {}
    *(volatile uint8_t *)&SPI6->DR = b;
}

static void lcd_cmd(uint8_t cmd, const uint8_t *data, unsigned len) {
    lcd_wait_dma();
    spi_wait_idle();
    pin_clr(DC_PORT, DC_PIN);
    spi_byte(cmd);
    spi_wait_idle();
    pin_set(DC_PORT, DC_PIN);
    for (unsigned i = 0; i < len; i++)
        spi_byte(data[i]);
    spi_wait_idle();
    (void)SPI6->DR; // drop RX junk
    (void)SPI6->SR;
}

static void lcd_cmd1(uint8_t cmd, uint8_t v) { lcd_cmd(cmd, &v, 1); }

void lcd_init(void) {
    RCC->APB2ENR |= RCC_APB2ENR_SPI6EN;
    __DSB();

    pin_clr(SEL_PORT, SEL_PIN);
    pin_setup(SEL_PORT, SEL_PIN, PIN_OUT, 0); // select the LCD, not the LED strip
    pin_set(DC_PORT, DC_PIN);
    pin_setup(DC_PORT, DC_PIN, PIN_OUT, 0);
    pin_set(GPIOG, 4);
    pin_setup(GPIOG, 4, PIN_OUT, 0); // reset released (high), as the bootloader left it
    pin_setup(GPIOG, 13, PIN_AF, 5);
    pin_setup(GPIOG, 14, PIN_AF, 5);
    pin_setup(GPIOG, 12, PIN_AF, 5);

    SPI6->CR1 = 0;
    SPI6->CR2 = 0;
    // master, mode 0, MSB first, 8 bit, software NSS, BR = fPCLK/2 (42 MHz)
    SPI6->CR1 = SPI_CR1_MSTR | SPI_CR1_SSM | SPI_CR1_SSI;
    SPI6->CR1 |= SPI_CR1_SPE;

    // DMA2 Stream5 Channel 1 = SPI6_TX
    DMA2_Stream5->CR = 0;
    while (DMA2_Stream5->CR & DMA_SxCR_EN) {}
    DMA2_Stream5->PAR = (uint32_t)&SPI6->DR;
    DMA2_Stream5->FCR = 0; // direct mode, like the official firmware
    NVIC_SetPriority(DMA2_Stream5_IRQn, 6); // the next band is rendered in it: below USB and audio
    NVIC_EnableIRQ(DMA2_Stream5_IRQn);

    lcd_cmd1(0x36, 0xE0); // MADCTL: MY|MX|MV -> landscape 480x320 (Prusa DEFAULT_MADCTL)
    lcd_cmd1(0x3A, 0x66); // COLMOD: 18 bit
    lcd_cmd(0x21, 0, 0);  // inversion on
    lcd_cmd(0x11, 0, 0);  // sleep out (no-op if already awake)
    board_delay_ms(5);
    lcd_cmd(0x29, 0, 0);  // display on

    if (board_xlcd_bom_id() >= 29) {
        // "new manufacturer" panel with backlight control (Prusa: has_display_backlight_control)
        lcd_cmd1(0x53, 0x24); // WRCTRLD: BCTRL | BL
        lcd_cmd1(0xC8, 0xB1); // CABCCTRL2: inverted brightness PWM
    }
    lcd_cmd1(0x51, 0xFF); // brightness max
}

void lcd_set_window(uint16_t x, uint16_t y, uint16_t w, uint16_t h) {
    const uint16_t x1 = x + w - 1, y1 = y + h - 1;
    const uint8_t ca[4] = { x >> 8, x & 0xFF, x1 >> 8, x1 & 0xFF };
    const uint8_t ra[4] = { y >> 8, y & 0xFF, y1 >> 8, y1 & 0xFF };
    lcd_cmd(0x2A, ca, 4);
    lcd_cmd(0x2B, ra, 4);
    lcd_cmd(0x2C, 0, 0); // RAMWR; D/C stays high for the pixel data
}

void lcd_write_bytes_dma(const uint8_t *data, uint32_t len) {
    lcd_wait_dma();
    while (len) {
        const uint32_t n = len > 65535 ? 65535 : len;
        dma_busy = true;
        DMA2->HIFCR = DMA_HIFCR_CTCIF5 | DMA_HIFCR_CHTIF5 | DMA_HIFCR_CTEIF5 | DMA_HIFCR_CDMEIF5 | DMA_HIFCR_CFEIF5;
        DMA2_Stream5->M0AR = (uint32_t)data;
        DMA2_Stream5->NDTR = n;
        DMA2_Stream5->CR = (1u << DMA_SxCR_CHSEL_Pos) | DMA_SxCR_MINC | DMA_SxCR_DIR_0 | DMA_SxCR_TCIE
            | DMA_SxCR_PL_1;
        SPI6->CR2 |= SPI_CR2_TXDMAEN;
        DMA2_Stream5->CR |= DMA_SxCR_EN;
        data += n;
        len -= n;
        if (len)
            lcd_wait_dma();
    }
}

void lcd_write_bytes_dma_cb(const uint8_t *data, uint32_t len, void (*done)(void)) {
    lcd_wait_dma();
    if (len > 65535) { // not for the callback path: the bands are a few KB
        lcd_write_bytes_dma(data, len);
        lcd_wait_dma();
        if (done)
            done();
        return;
    }
    dma_done_cb = done;
    lcd_write_bytes_dma(data, len);
}

void DMA2_Stream5_IRQHandler(void) {
    if (DMA2->HISR & (DMA_HISR_TCIF5 | DMA_HISR_TEIF5))
        dma_finished();
}

void lcd_wait_dma(void) {
    // Polls the DMA flags too, so this also works with interrupts blocked
    // (e.g. on the fault screen, which runs inside the HardFault handler).
    uint32_t spins = 0;
    while (dma_busy) {
        const uint32_t pm = __get_PRIMASK();
        __disable_irq(); // the interrupt must not take the same completion
        if (dma_busy && (DMA2->HISR & (DMA_HISR_TCIF5 | DMA_HISR_TEIF5))) {
            __set_PRIMASK(pm);
            if (dma_done_cb) { // a band: let the interrupt handler deal with it
                if (pm)        // ...unless interrupts are off (error screen): drop the chain
                    dma_done_cb = 0, dma_finished();
            } else {
                dma_finished();
            }
        } else {
            __set_PRIMASK(pm);
            if (++spins > 20000000u) { // ~0.5 s: never hang on a stuck transfer
                dma_done_cb = 0;
                DMA2_Stream5->CR &= ~DMA_SxCR_EN;
                dma_busy = false;
            }
        }
    }
    if (SPI6->CR2 & SPI_CR2_TXDMAEN) {
        spi_wait_idle();
        SPI6->CR2 &= ~SPI_CR2_TXDMAEN;
        (void)SPI6->DR;
        (void)SPI6->SR; // clear overrun from the unread RX bytes
    }
}

void lcd_end_write(void) { lcd_wait_dma(); }

static void spi_set_prescaler(uint32_t br) {
    spi_wait_idle();
    SPI6->CR1 &= ~SPI_CR1_SPE;
    SPI6->CR1 = (SPI6->CR1 & ~SPI_CR1_BR) | br;
    SPI6->CR1 |= SPI_CR1_SPE;
}

void lcd_select(void) {
    lcd_wait_dma();                    // until the last bit is out
    pin_clr(SEL_PORT, SEL_PIN);        // the display, not the LED chain
    spi_set_prescaler(0);              // fPCLK/2 = 42 MHz
}

// The status LEDs under the display listen to MOSI while the display is deselected (leds.c).
// The order of Prusa's GuiLedsWriter::write: 10.5 MHz, NOP (so MOSI is low), deselect the
// display, send, select it again, back to full speed.
void lcd_write_leds(const uint8_t *data, unsigned len) {
    lcd_wait_dma();                    // the frame is out
    spi_set_prescaler(SPI_CR1_BR_1);   // fPCLK/8 = 10.5 MHz
    lcd_cmd(0x00, 0, 0);               // NOP: the last byte before the switch, MOSI ends low
    pin_set(SEL_PORT, SEL_PIN);        // display deselected: MOSI drives the LED chain
    lcd_write_bytes_dma(data, len);    // DMA: interrupts can't stretch the pulses
    lcd_select();                      // after the last (low) bit
}

// Pixel bytes go out as B, G, R (what Prusa's Color struct sends); top 6 bits used.
static inline void put_rgb(uint8_t *p, uint32_t rgb) {
    p[0] = rgb & 0xFC;
    p[1] = (rgb >> 8) & 0xFC;
    p[2] = (rgb >> 16) & 0xFC;
}

static uint8_t fill_buf[480 * 3];

void lcd_fill(uint16_t x, uint16_t y, uint16_t w, uint16_t h, uint32_t rgb) {
    lcd_wait_dma();
    for (unsigned i = 0; i < w; i++)
        put_rgb(&fill_buf[i * 3], rgb);
    lcd_set_window(x, y, w, h);
    for (unsigned r = 0; r < h; r++) {
        lcd_write_bytes_dma(fill_buf, w * 3u);
        lcd_wait_dma();
    }
    lcd_end_write();
}

void lcd_text(uint16_t x, uint16_t y, const char *s, uint32_t fg, uint32_t bg, unsigned scale) {
    if (scale < 1) scale = 1;
    const unsigned cw = 6 * scale, ch = 8 * scale;
    for (; *s; s++, x += cw) {
        if (*s == '\n') { y += ch; x = (uint16_t)(0 - cw + 8); continue; }
        if (x + cw > LCD_W) { x = 8; y += ch; }
        if (y + ch > LCD_H) return;
        const unsigned c = (*s < 0x20 || *s > 0x7E) ? '?' - 0x20 : *s - 0x20;
        lcd_set_window(x, y, cw, ch);
        for (unsigned row = 0; row < ch; row++) {
            for (unsigned col = 0; col < cw; col++) {
                const unsigned fc = col / scale, fr = row / scale;
                const bool on = fc < 5 && fr < 7 && (font5x7[c][fc] >> fr) & 1;
                put_rgb(&fill_buf[col * 3], on ? fg : bg);
            }
            lcd_write_bytes_dma(fill_buf, cw * 3);
            lcd_wait_dma();
        }
    }
    lcd_end_write();
}
