// GT911 touch controller on I2C3 (PA8 = SCL, PC9 = SDA), bit-banged at ~100 kHz.
//
// READ-ONLY use of the chip: the only register this file ever writes is the touch
// status register 0x814E (writing 0 there acknowledges a report, nothing persists).
// The configuration block 0x8047..0x8100 lives in the GT911's own flash and is never
// written; touch_write_reg() refuses any other address.
//
// I2C3 carries only the touch controller. The config EEPROM (ST25DV64K) is on I2C2,
// which this firmware never configures.
#include "touch.h"

#include "board.h"

#define SCL_PORT GPIOA
#define SCL_PIN  8
#define SDA_PORT GPIOC
#define SDA_PIN  9

#define GT911_REG_PRODUCT_ID 0x8140
#define GT911_REG_STATUS     0x814E
#define GT911_REG_POINT1     0x814F

static uint8_t gt_addr; // 7-bit address, 0 = no touch controller found

static void i2c_delay(void) {
    // ~2.5 us at 168 MHz -> ~100 kHz bus
    for (volatile int i = 0; i < 70; i++) {}
}

static inline void scl_hi(void) { pin_set(SCL_PORT, SCL_PIN); }
static inline void scl_lo(void) { pin_clr(SCL_PORT, SCL_PIN); }
static inline void sda_hi(void) { pin_set(SDA_PORT, SDA_PIN); }
static inline void sda_lo(void) { pin_clr(SDA_PORT, SDA_PIN); }
static inline bool sda_in(void) { return pin_read(SDA_PORT, SDA_PIN); }

static void scl_release_wait(void) {
    scl_hi();
    for (int i = 0; i < 1000 && !pin_read(SCL_PORT, SCL_PIN); i++) // clock stretching
        i2c_delay();
}

static void i2c_start(void) {
    sda_hi();
    scl_release_wait();
    i2c_delay();
    sda_lo();
    i2c_delay();
    scl_lo();
    i2c_delay();
}

static void i2c_stop(void) {
    sda_lo();
    i2c_delay();
    scl_release_wait();
    i2c_delay();
    sda_hi();
    i2c_delay();
}

static bool i2c_write_byte(uint8_t b) {
    for (int i = 7; i >= 0; i--) {
        if (b & (1u << i)) sda_hi(); else sda_lo();
        i2c_delay();
        scl_release_wait();
        i2c_delay();
        scl_lo();
    }
    sda_hi(); // release for ACK
    i2c_delay();
    scl_release_wait();
    i2c_delay();
    const bool ack = !sda_in();
    scl_lo();
    i2c_delay();
    return ack;
}

static uint8_t i2c_read_byte(bool ack) {
    uint8_t b = 0;
    sda_hi();
    for (int i = 7; i >= 0; i--) {
        i2c_delay();
        scl_release_wait();
        i2c_delay();
        if (sda_in()) b |= 1u << i;
        scl_lo();
    }
    if (ack) sda_lo(); else sda_hi();
    i2c_delay();
    scl_release_wait();
    i2c_delay();
    scl_lo();
    sda_hi();
    i2c_delay();
    return b;
}

static void i2c_bus_recover(void) {
    sda_hi();
    for (int i = 0; i < 9; i++) {
        scl_lo();
        i2c_delay();
        scl_release_wait();
        i2c_delay();
    }
    i2c_stop();
}

static bool touch_read(uint8_t addr, uint16_t reg, uint8_t *buf, unsigned len) {
    i2c_start();
    if (!i2c_write_byte(addr << 1) || !i2c_write_byte(reg >> 8) || !i2c_write_byte(reg & 0xFF)) {
        i2c_stop();
        return false;
    }
    i2c_start(); // repeated start
    if (!i2c_write_byte((addr << 1) | 1)) {
        i2c_stop();
        return false;
    }
    for (unsigned i = 0; i < len; i++)
        buf[i] = i2c_read_byte(i + 1 < len);
    i2c_stop();
    return true;
}

static bool touch_write_reg(uint16_t reg, uint8_t value) {
    if (reg != GT911_REG_STATUS) // hard guard: never write config/anything else
        return false;
    i2c_start();
    const bool ok = i2c_write_byte(gt_addr << 1) && i2c_write_byte(reg >> 8) && i2c_write_byte(reg & 0xFF) && i2c_write_byte(value);
    i2c_stop();
    return ok;
}

bool touch_init(void) {
    // Open drain with internal pull-ups (the board has its own pull-ups too).
    pin_set(SCL_PORT, SCL_PIN);
    pin_set(SDA_PORT, SDA_PIN);
    pin_setup(SCL_PORT, SCL_PIN, PIN_OUT_OD, 0);
    pin_setup(SDA_PORT, SDA_PIN, PIN_OUT_OD, 0);
    // PC8 (touch INT) is also the 1-wire line of the display's EEPROM: leave it alone.
    i2c_bus_recover();

    static const uint8_t candidates[2] = { 0x5D, 0x14 };
    for (unsigned i = 0; i < 2; i++) {
        uint8_t id[4];
        if (touch_read(candidates[i], GT911_REG_PRODUCT_ID, id, 4) && id[0] == '9') { // "911"
            gt_addr = candidates[i];
            return true;
        }
    }
    gt_addr = 0;
    return false;
}

bool touch_present(void) { return gt_addr != 0; }

int touch_poll(touch_point_t *pts, int max_pts) {
    if (!gt_addr)
        return -1;
    uint8_t status;
    if (!touch_read(gt_addr, GT911_REG_STATUS, &status, 1))
        return -1;
    if (!(status & 0x80))
        return -2; // no new report since last time: caller keeps previous state

    int n = status & 0x0F;
    if (n > max_pts) n = max_pts;
    if (n > 2) n = 2; // Prusa's GT911 config reports at most 2 points
    uint8_t raw[16];
    if (n > 0 && !touch_read(gt_addr, GT911_REG_POINT1, raw, (unsigned)n * 8)) {
        touch_write_reg(GT911_REG_STATUS, 0);
        return -1;
    }
    for (int i = 0; i < n; i++) {
        const uint8_t *p = &raw[i * 8];
        // Same decoding as Prusa's TouchPointData_GT911: id, "y", "x" (little endian)
        pts[i].id = p[0];
        pts[i].y = (uint16_t)(p[1] | (p[2] << 8));
        pts[i].x = (uint16_t)(p[3] | (p[4] << 8));
    }
    touch_write_reg(GT911_REG_STATUS, 0); // acknowledge (not persistent)
    return n;
}
