// PC unit test of the printer-only logic that the engine test can't reach:
//   input.c: the knob (click = one action on release, hold 1 s = menu / back,
//            hold 10 s = quit question, double click = walk without touch),
//   fans.c:  BOM id from the OTP block, fan polarity, hotend fan only while the nozzle
//            is hot (with hysteresis; 1 s full, then 50 % whatever the polarity), print
//            fan off,
//   leds.c:  the bit stream for the status LEDs, decoded the way a WS2811 reads it
//            (colours, backlight always 100 %, pulse lengths, latch gap), red per hit.
// The sources are compiled unchanged against fake registers (tools/unit_test/fake).
//   make unit-test
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "board.h"
#include "fans.h"
#include "input.h"
#include "lcd.h"
#include "leds.h"
#include "i_xbuddy.h"

GPIO_TypeDef fake_gpiod, fake_gpioe, fake_gpiog;
volatile uint32_t g_ms;
uint8_t fake_otp[64];

static int failures;
#define CHECK(cond, ...) do { if (!(cond)) { printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); failures++; } } while (0)

// ---------------------------------------------------------------------------
// Knob
// ---------------------------------------------------------------------------

static bool button_down;
static uint32_t keys_seen;  // every key bit input_update returned
static int clicks_seen, starts, as, bs, quits;
static uint32_t prev_keys;

static void run_ms(uint32_t ms, bool menu, bool attract) {
    for (uint32_t i = 0; i < ms; i++) {
        // PG3 is active low, encoder pins PD12/PD13 idle high
        fake_gpiog.IDR = button_down ? 0 : (1u << 3);
        fake_gpiod.IDR = (1u << 12) | (1u << 13);
        g_ms++;
        input_tick_1ms();
        if (g_ms % 50 == 0) { // the game polls at ~20 fps
            const uint32_t k = input_update(menu, attract);
            const uint32_t pressed = k & ~prev_keys;
            prev_keys = k;
            keys_seen |= k;
            if (pressed & VK_START) starts++;
            if (pressed & VK_A) as++;
            if (pressed & VK_B) bs++;
            if (input_take_quit_prompt()) quits++;
            xb_ticcmd_extra_t x;
            I_XBuddyTiccmd(&x);
            clicks_seen += x.clicks;
        }
    }
}

static void reset_counts(void) { clicks_seen = starts = as = bs = quits = 0; keys_seen = 0; }

static void press(uint32_t hold_ms, bool menu) {
    button_down = true;
    run_ms(hold_ms, menu, false);
    button_down = false;
    run_ms(300, menu, false);
}

static void test_knob(void) {
    input_init(false);
    run_ms(500, false, false);

    reset_counts();
    press(120, false);
    CHECK(clicks_seen == 1 && starts == 0, "short click in game: %d click(s), %d START", clicks_seen, starts);

    reset_counts();
    press(1300, false);
    CHECK(clicks_seen == 0 && starts == 1, "hold 1.3 s in game: %d click(s) (want 0), %d START (want 1)", clicks_seen, starts);

    reset_counts();
    button_down = true;
    run_ms(900, false, false);
    CHECK(starts == 0 && clicks_seen == 0, "0.9 s into a hold: nothing yet (%d START, %d clicks)", starts, clicks_seen);
    button_down = false;
    run_ms(300, false, false);
    CHECK(clicks_seen == 1, "0.9 s press is still a click (%d)", clicks_seen);

    reset_counts();
    press(120, true);
    CHECK(as == 1 && clicks_seen == 0, "click in menu: %d A, %d clicks", as, clicks_seen);

    reset_counts();
    press(1300, true);
    CHECK(bs == 1 && as == 0, "hold in menu: %d B (want 1), %d A (want 0)", bs, as);

    reset_counts();
    press(10500, false);
    CHECK(quits == 1 && starts == 1 && clicks_seen == 0, "hold 10.5 s: %d quit question(s), %d START, %d clicks", quits, starts, clicks_seen);

    reset_counts();
    button_down = true;
    run_ms(100, false, true);
    button_down = false;
    run_ms(300, false, true);
    CHECK(starts == 1 && clicks_seen == 0, "click on the title screen: %d START, %d clicks", starts, clicks_seen);

    // no touch screen: double click toggles walking forward (and still fires twice)
    reset_counts();
    button_down = true; run_ms(80, false, false); button_down = false; run_ms(120, false, false);
    button_down = true; run_ms(80, false, false); button_down = false; run_ms(400, false, false);
    CHECK((prev_keys & VK_UP) && clicks_seen == 2, "double click: walking %d, %d clicks", !!(prev_keys & VK_UP), clicks_seen);
    reset_counts();
    press(1300, false); // the menu stops walking
    CHECK(!(prev_keys & VK_UP), "holding for the menu stops walking");
}

// ---------------------------------------------------------------------------
// Fans
// ---------------------------------------------------------------------------

uint16_t fake_nozzle_raw = 4095;
int fake_adc_inits;

// Run the fan logic for ms milliseconds at a nozzle ADC value; returns how many of
// those milliseconds the hotend fan was driven (and the print fan in *pf_ms). The pin
// itself (high = driven on a normal board) is counted in hb_high.
static long hb_high;

static long fan_run(int ms, uint16_t raw, bool inv, long *pf_ms) {
    long hb_on = 0;
    fake_nozzle_raw = raw;
    hb_high = 0;
    for (int i = 0; i < ms; i++) {
        g_ms++;
        fans_tick_1ms();
        hb_on += ((fake_gpioe.ODR >> 9) & 1) != inv; // logical: true = fan driven
        hb_high += (fake_gpioe.ODR >> 9) & 1;
        if (pf_ms) *pf_ms += ((fake_gpioe.ODR >> 11) & 1) != inv;
    }
    return hb_on;
}

// ADC values from Prusa's thermistor tables 55 / 2005 (10-bit x4): 25 C = 4052,
// 40 C = 4012, 45 C ~ 3992, 50 C = 3972, 60 C = 3916.
static void fan_case(const char *name, const uint8_t *otp, int otp_len, int want_bom, bool want_inverted) {
    memset(fake_otp, 0xFF, sizeof(fake_otp));
    memcpy(fake_otp, otp, otp_len);
    memset(&fake_gpioe, 0, sizeof(fake_gpioe));
    g_ms = 0;
    fake_adc_inits = 0;
    fake_nozzle_raw = 4052;
    fans_init();
    const bool inv = want_inverted;
    CHECK(board_bom_id() == want_bom, "%s: BOM %d, want %d", name, board_bom_id(), want_bom);
    CHECK((fake_gpioe.MODER & (1u << 9)) && (fake_gpioe.MODER & (1u << 11)), "%s: fan pins are outputs", name);
    CHECK(fake_adc_inits == 1, "%s: nozzle ADC set up", name);
    CHECK(((fake_gpioe.ODR >> 9) & 1) == inv && ((fake_gpioe.ODR >> 11) & 1) == inv, "%s: both fans off at start", name);

    long pf = 0;
    long cold = fan_run(10000, 4052, inv, &pf);         // 25 C for 10 s
    CHECK(cold == 0, "%s: cold nozzle, hotend fan on for %ld ms (want off)", name, cold);
    long start = fan_run(200, 3916, inv, &pf);          // 60 C: noticed within 0.2 s
    CHECK(start > 0, "%s: hot nozzle, hotend fan still off after 200 ms", name);
    long delay = 200 - start;
    long kicked = fan_run(1000 - start, 3916, inv, &pf); // then 1 s at full speed
    CHECK(kicked == 1000 - start, "%s: hot nozzle, full speed for only %ld ms of the first second", name, start + kicked);
    long hot = fan_run(1000, 3916, inv, &pf);           // then 50 %: the pin is high half
    CHECK(hot == 500 && hb_high == 500, "%s: hot nozzle, hotend fan %ld ms on, pin %ld ms high (want 500, 500)", name, hot, hb_high);
    long warm = fan_run(3000, 4004, inv, &pf);          // 42 C: still on (hysteresis)
    CHECK(warm == 1500, "%s: 42 C after hot, hotend fan on for %ld of 3000 ms (want 1500)", name, warm);
    fan_run(250, 4020, inv, &pf);                        // 38 C: switches off
    long cooled = fan_run(3000, 4020, inv, &pf);
    CHECK(cooled == 0, "%s: 38 C, hotend fan on for %ld ms (want off)", name, cooled);
    long warm2 = fan_run(3000, 4004, inv, &pf);         // 42 C from cold: stays off
    CHECK(warm2 == 0, "%s: 42 C from cold, hotend fan on for %ld ms (want off)", name, warm2);
    long open = fan_run(3000, 4095, inv, &pf);          // thermistor unplugged
    CHECK(open == 0, "%s: unplugged thermistor, hotend fan on for %ld ms", name, open);
    long shorted = fan_run(2000, 0, inv, &pf);          // shorted: reads very hot
    CHECK(shorted >= 1300, "%s: shorted thermistor, hotend fan on for only %ld of 2000 ms", name, shorted);
    CHECK(pf == 0, "%s: print fan on for %ld ms (want off)", name, pf);
    fans_fault();
    const bool hb = ((fake_gpioe.ODR >> 9) & 1) != inv, pfn = ((fake_gpioe.ODR >> 11) & 1) != inv;
    CHECK(hb && !pfn, "%s: fault state = hotend fan on, print fan off", name);
    long after = fan_run(1000, 4052, inv, NULL);
    CHECK(after == 1000, "%s: after a fault the hotend fan stays on (%ld of 1000 ms)", name, after);
    printf("fans %-28s BOM %3d %-8s cold: off, hot: on in %ld ms, 1 s full, then 50 %%; print fan off\n",
           name, board_bom_id(), inv ? "inverted" : "normal", delay);
}

// ---------------------------------------------------------------------------
// Status LEDs
// ---------------------------------------------------------------------------

static uint8_t led_bytes[LEDS_BUF_SIZE];
static unsigned led_len, led_writes;

void lcd_write_leds(const uint8_t *data, unsigned len) {
    CHECK(len <= sizeof(led_bytes), "LED data %u bytes, buffer %zu", len, sizeof(led_bytes));
    memcpy(led_bytes, data, len < sizeof(led_bytes) ? len : sizeof(led_bytes));
    led_len = len;
    led_writes++;
}

// Read the SPI bits as a WS2811 does at 10.5 MHz (95.2 ns a bit): a high pulse of 3 bits
// (286 ns) then 9 low is a 0, 7 high (667 ns) then 6 low a 1; after the last bit the line
// must stay low for >= 51 us (536 bits) so the colours latch. Fills grb[driver][0..2] =
// green, red, blue and the gap in *gap_bits; false if any pulse is out of spec.
static bool led_decode(uint8_t grb[LEDS_DRIVERS][3], unsigned *gap_bits) {
    const unsigned nbits = led_len * 8;
    unsigned pos = 0;
    memset(grb, 0, LEDS_DRIVERS * 3);
    #define SPI_BIT(i) ((led_bytes[(i) / 8] >> (7 - (i) % 8)) & 1)
    for (unsigned bit = 0; bit < LEDS_DRIVERS * 24; bit++) {
        unsigned high = 0, low = 0;
        while (pos < nbits && SPI_BIT(pos)) { high++; pos++; }
        while (pos < nbits && !SPI_BIT(pos)) { low++; pos++; }
        if (high != 7 && high != 3) { printf("    bit %u: high for %u SPI bits\n", bit, high); return false; }
        const unsigned want_low = high == 7 ? 6 : 9;
        if (bit + 1 < LEDS_DRIVERS * 24) {
            if (low != want_low) { printf("    bit %u: low for %u SPI bits\n", bit, low); return false; }
        } else {
            if (low < want_low) return false;
            *gap_bits = low - want_low; // the latch gap after the last bit
        }
        if (high == 7) grb[bit / 24][bit % 24 / 8] |= (uint8_t)(0x80 >> (bit % 8));
    }
    #undef SPI_BIT
    return pos == nbits && *gap_bits >= 536;
}

static unsigned led_gap;

static void led_expect(const char *what, uint8_t red) {
    uint8_t grb[LEDS_DRIVERS][3];
    const bool ok = led_decode(grb, &led_gap);
    CHECK(ok, "%s: LED bit stream out of spec", what);
    if (!ok) return;
    for (int d = 0; d < 3; d++)
        CHECK(grb[d][0] == 0 && grb[d][1] == red && grb[d][2] == 0,
              "%s: LED %d is G%u R%u B%u, want R%u", what, d + 1, grb[d][0], grb[d][1], grb[d][2], red);
    CHECK(grb[3][0] == 255 && grb[3][1] == 0 && grb[3][2] == 0,
          "%s: backlight driver is G%u R%u B%u, want G255 (100 %%)", what, grb[3][0], grb[3][1], grb[3][2]);
}

static void test_leds(void) {
    leds_init();
    CHECK(led_writes == 1, "leds_init wrote %u times", led_writes);
    led_expect("start", 0);

    leds_damage(0);
    CHECK(led_writes == 1, "no hit, LEDs written again (%u writes)", led_writes);
    leds_damage(10);
    CHECK(led_writes == 2, "a hit didn't write the LEDs");
    led_expect("hit 10", leds_damage_red(10));
    leds_damage(10);
    CHECK(led_writes == 2, "same level written again");
    leds_damage(200);
    led_expect("big hit", 255);
    leds_damage(0);
    led_expect("after the hit", 0);

    int prev = 0;
    for (int c = 1; c <= 100; c++) {
        const int r = leds_damage_red(c);
        CHECK(r >= prev && r >= 96, "damage %d: red %d", c, r);
        prev = r;
    }
    CHECK(leds_damage_red(0) == 0 && leds_damage_red(-5) == 0, "no damage, red not off");
    CHECK(leds_damage_red(40) == 255, "damage 40: red %d, want full", leds_damage_red(40));
    printf("leds: 4 drivers, %u bytes at 10.5 MHz, 1 = 667/571 ns, 0 = 286/857 ns, latch %u us; "
           "hit 1 = red %d, hit 10 = %d, >= 40 = 255; backlight 100 %% in every write\n",
           led_len, led_gap * 1000 / 10500, leds_damage_red(1), leds_damage_red(10));
}

static void test_fans(void) {
    static const uint8_t blank[1] = { 0xFF };
    static const uint8_t v0[4] = { 0x00, 0x01, 0x02, 0x00 }; // board revision, no BOM id
    static const uint8_t v3_bom33[4] = { 3, 76, 0, 33 };
    static const uint8_t v5_bom37[4] = { 5, 32, 0, 37 };
    static const uint8_t v2_bom42[4] = { 2, 32, 0, 42 };
    fan_case("blank OTP", blank, 1, 0, true);
    fan_case("OTP v0 (no BOM id)", v0, 4, 0, true);
    fan_case("OTP v3, BOM 33", v3_bom33, 4, 33, true);
    fan_case("OTP v5, BOM 37", v5_bom37, 4, 37, false);
    fan_case("OTP v2, BOM 42", v2_bom42, 4, 42, false);
}

int main(void) {
    test_knob();
    test_fans();
    test_leds();
    if (failures) { printf("%d check(s) failed\n", failures); return 1; }
    printf("OK: knob, fan and LED logic\n");
    return 0;
}
