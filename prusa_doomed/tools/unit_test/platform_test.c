// PC unit test of the printer-only logic that the engine test can't reach:
//   input.c: the knob (click = one action on release, hold 1 s = menu / back,
//            hold 10 s = quit question, double click = walk without touch); touch: a tap
//            on the right half = next weapon, the test cheat (the halves tapped by turns,
//            20 times each, quickly = god mode on/off, never in a menu),
//   fans.c:  BOM id from the OTP block, fan polarity, hotend fan only while the nozzle
//            is hot (with hysteresis; 1 s full, then 50 % whatever the polarity), print
//            fan off,
//   leds.c:  the bit stream for the status LEDs, decoded the way a WS2811 reads it
//            (colours, backlight always 100 %, pulse lengths, latch gap); red after a hit
//            held and faded out, the middle LED yellow while a gun fires,
//   safe_state.c, otp.c: for the xBuddy and for every XLBuddy revision, exactly the pins
//            of Prusa's PIN_TABLE that switch something off are driven, at the official
//            idle level, and no other pin is touched (I2C, external flash, toolheads...).
// The sources are compiled unchanged against fake registers (tools/unit_test/fake).
//   make unit-test
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "board.h"
#include "fans.h"
#include "otp.h"
#include "input.h"
#include "lcd.h"
#include "leds.h"
#include "touch.h"
#include "i_xbuddy.h"

GPIO_TypeDef fake_gpioa, fake_gpiob, fake_gpioc, fake_gpiod, fake_gpioe, fake_gpiof, fake_gpiog;
volatile uint32_t g_ms;
uint8_t fake_otp[64];
touch_point_t fake_touch;
bool fake_touching;

static int failures;
#define CHECK(cond, ...) do { if (!(cond)) { printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); failures++; } } while (0)

// ---------------------------------------------------------------------------
// Knob
// ---------------------------------------------------------------------------

static bool button_down;
static uint32_t keys_seen;  // every key bit input_update returned
static int clicks_seen, starts, as, bs, quits, weapons_seen, gods_seen;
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
            weapons_seen += x.weapon_next;
            gods_seen += x.god_mode;
        }
    }
}

static void reset_counts(void) {
    clicks_seen = starts = as = bs = quits = weapons_seen = gods_seen = 0;
    keys_seen = 0;
}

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

static void led_expect(const char *what, uint8_t red, bool flash) {
    uint8_t grb[LEDS_DRIVERS][3];
    const bool ok = led_decode(grb, &led_gap);
    CHECK(ok, "%s: LED bit stream out of spec", what);
    if (!ok) return;
    for (int d = 0; d < 3; d++) {
        const bool yellow = flash && d == 1; // only the middle LED shows the shot
        const uint8_t want_r = yellow ? 255 : red, want_g = yellow ? 255 : 0;
        CHECK(grb[d][0] == want_g && grb[d][1] == want_r && grb[d][2] == 0,
              "%s: LED %d is G%u R%u B%u, want G%u R%u", what, d + 1, grb[d][0], grb[d][1], grb[d][2],
              want_g, want_r);
    }
    CHECK(grb[3][0] == 255 && grb[3][1] == 0 && grb[3][2] == 0,
          "%s: backlight driver is G%u R%u B%u, want G255 (100 %%)", what, grb[3][0], grb[3][1], grb[3][2]);
}

// Doom's damage counter t_ms after a hit that set it to dc: 1 off per tic (35 per second).
static int damage_after(int dc, uint32_t t_ms) {
    const int left = dc - (int)(t_ms * 35 / 1000);
    return left > 0 ? left : 0;
}

// The red of the left LED in the last write (999: the bit stream was out of spec).
static unsigned last_red(void) {
    uint8_t grb[LEDS_DRIVERS][3];
    unsigned gap;
    return led_decode(grb, &gap) ? grb[0][1] : 999;
}

// Frames every 40 ms from t0 to t1 after a hit of dc at t_hit, Doom's damage counter going
// down meanwhile. Checks the red never rises; returns until when it stayed full (ms after
// the hit) and sets *off_at to when it went dark.
static unsigned play(uint32_t t0, uint32_t t1, uint32_t t_hit, int dc, uint32_t *off_at) {
    unsigned prev = 999, full_until = 0;
    *off_at = 0;
    for (uint32_t t = t0; t <= t1; t += 40) {
        leds_update(t, true, damage_after(dc, t - t_hit), false);
        const unsigned r = last_red();
        CHECK(r <= prev, "t %u ms: red rose from %u to %u without a hit", t - t_hit, prev, r);
        if (r == leds_hit_peak(dc)) full_until = t - t_hit;
        if (r == 0 && !*off_at) *off_at = t - t_hit;
        prev = r;
    }
    return full_until;
}

static void test_leds(void) {
    leds_init();
    CHECK(led_writes == 1, "leds_init wrote %u times", led_writes);
    led_expect("start", 0, false);

    // No hit: nothing to write.
    leds_update(0, true, 0, false);
    leds_update(40, true, 0, false);
    CHECK(led_writes == 1, "no hit, LEDs written again (%u writes)", led_writes);

    // A small hit: full red, held 500 ms, then a slow fade, off after 2 s.
    const uint32_t t_hit = 1000;
    leds_update(t_hit, true, 10, false);
    CHECK(led_writes == 2, "a hit didn't write the LEDs");
    led_expect("hit 10", leds_hit_peak(10), false);
    const unsigned writes = led_writes;
    leds_update(t_hit + 10, true, 10, false);
    CHECK(led_writes == writes, "same colour written again");
    uint32_t off_small;
    const unsigned held_small = play(t_hit + 40, t_hit + 2600, t_hit, 10, &off_small);
    CHECK(held_small >= 480 && held_small < 520, "small hit: full red for %u ms, want 500", held_small);
    CHECK(off_small >= 1990 && off_small <= 2040, "small hit: off after %u ms, want 2000", off_small);
    CHECK(leds_fade(200, 750) > 40 && leds_fade(200, 750) < 60, "halfway through the fade: %u, want ~50",
          leds_fade(200, 750));

    // A big hit: held while Doom's screen is red (100 tics = 2.86 s), then the same fade.
    const uint32_t t_big = 10000;
    leds_update(t_big, true, 100, false);
    led_expect("big hit", 255, false);
    uint32_t off_big;
    const unsigned held_big = play(t_big + 40, t_big + 5000, t_big, 100, &off_big);
    CHECK(held_big >= 2800 && held_big <= 2900, "big hit: full red for %u ms, want ~2860", held_big);
    CHECK(off_big >= 4300 && off_big <= 4420, "big hit: off after %u ms, want ~4360", off_big);

    // A new hit while fading: back to full.
    const uint32_t t_a = 20000;
    leds_update(t_a, true, 10, false);
    leds_update(t_a + 1200, true, 0, false);     // fading by now
    const unsigned fading = last_red();
    CHECK(fading > 0 && fading < leds_hit_peak(10), "fading red %u", fading);
    leds_update(t_a + 1240, true, 5, false);     // hit again
    CHECK(last_red() == leds_hit_peak(5), "second hit: red %u, want %u", last_red(), leds_hit_peak(5));

    // Firing: the middle LED yellow, the others keep the red.
    leds_update(t_a + 1280, true, 4, true);
    led_expect("hit + shot", leds_hit_peak(5), true);
    leds_update(t_a + 1320, true, 3, false);
    led_expect("hit, shot over", leds_hit_peak(5), false);
    leds_update(t_a + 9000, true, 0, true);
    led_expect("shot alone", 0, true);
    leds_update(t_a + 9040, true, 0, false);
    led_expect("all off", 0, false);

    // Leaving the level (intermission, quit): all off at once.
    leds_update(30000, true, 50, true);
    leds_update(30040, false, 50, true);
    led_expect("out of the level", 0, false);
    leds_update(30080, true, 0, false);
    CHECK(last_red() == 0, "back in a level with no hit: red %u", last_red());

    int prev = 0;
    for (int c = 1; c <= 100; c++) {
        const int r = leds_hit_peak(c);
        CHECK(r >= prev && r >= 160, "damage %d: red %d", c, r);
        prev = r;
    }
    CHECK(leds_hit_peak(0) == 0 && leds_hit_peak(-5) == 0, "no damage, red not off");
    printf("leds: 4 drivers, %u bytes at 10.5 MHz, 1 = 667/571 ns, 0 = 286/857 ns, latch %u us; "
           "hit: red %d-255, full %u ms (big hit %u ms), off after %u ms (%u ms); shot: middle yellow; "
           "backlight 100 %% in every write\n",
           led_len, led_gap * 1000 / 10500, leds_hit_peak(1), held_small, held_big, off_small, off_big);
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

// ---------------------------------------------------------------------------
// Safe state (safe_state.c, built twice: -DXB_XL=0 and -DXB_XL=1)
// ---------------------------------------------------------------------------

void board_safe_state_xbuddy(void);
void board_safe_state_xl(void);
const char *board_describe_xbuddy(void);
const char *board_describe_xl(void);

typedef struct { char port; uint8_t pin; uint8_t level; } pin_level_t;

static GPIO_TypeDef *const ports[7] = { &fake_gpioa, &fake_gpiob, &fake_gpioc, &fake_gpiod,
                                        &fake_gpioe, &fake_gpiof, &fake_gpiog };

static void set_bom(uint8_t bom) {
    memset(fake_otp, 0xFF, sizeof(fake_otp));
    if (bom) { fake_otp[0] = 5; fake_otp[3] = bom; } // OTP layout v5; BOM 0 = blank OTP
}

static int driven; // pins the last case drove

// After safe_state: every pin in want is an output at its level; no other pin touched.
static void expect_pins(const char *name, const pin_level_t *want, int n) {
    driven = 0;
    for (int p = 0; p < 7; p++) {
        for (unsigned pin = 0; pin < 16; pin++) {
            const GPIO_TypeDef *g = ports[p];
            const bool touched = (g->TOUCHED >> pin) & 1, out = (g->MODER >> pin) & 1;
            const bool level = (g->ODR >> pin) & 1;
            int w = -1;
            for (int i = 0; i < n; i++)
                if (want[i].port == 'A' + p && want[i].pin == pin) w = i;
            if (w < 0) {
                CHECK(!touched, "%s: P%c%u touched, not in Prusa's list", name, 'A' + p, pin);
            } else {
                CHECK(out && level == want[w].level, "%s: P%c%u %s %d, want output %d", name, 'A' + p,
                      pin, out ? "output" : "not an output,", level, want[w].level);
                driven++;
            }
        }
    }
}

// Pins this firmware must never touch on the XL (on top of "only the listed ones").
static const pin_level_t xl_never[] = {
    { 'B', 6, 0 }, { 'B', 7, 0 },   // I2C1: USB-C controller
    { 'F', 0, 0 }, { 'F', 1, 0 },   // I2C2: config EEPROM, toolhead reset expander
    { 'F', 2, 0 },                  // external flash chip select (SPI5)
    { 'E', 7, 0 },                  // expander reset
    { 'G', 1, 0 }, { 'G', 2, 0 },   // RS485 direction (toolheads, modular bed)
    { 'E', 14, 0 },                 // splitter 5 V
    { 'F', 4, 0 },                  // ESP power
    { 'F', 13, 0 }, { 'G', 7, 0 },  // USB power
    { 'B', 0, 0 }, { 'C', 0, 0 },   // analog inputs (xBuddy heater/thermistor pins)
    { 'D', 10, 0 }, { 'E', 11, 0 }, // xBuddy E enable, print fan: something else on the XL
    { 'F', 12, 0 }, { 'F', 15, 0 }, // analog multiplexer selects
};

static void xl_case(uint8_t bom) {
    char name[24];
    snprintf(name, sizeof name, "XL BOM %u", bom);
    for (int p = 0; p < 7; p++) memset(ports[p], 0, sizeof(GPIO_TypeDef));
    set_bom(bom);
    board_safe_state_xl();
    const bool alt = bom >= 9 || bom == 4, mux = bom >= 9;
    pin_level_t want[16] = {
        { 'B', 9, 1 },  // xyEnable (TMC enable is active low): disabled
        { 'B', 8, 1 },  // zEnable
        { 'G', 15, 1 }, // xCs
        { 'B', 5, 1 },  // yCs
        { 'G', 10, 1 }, // zCs
        { 'D', 3, 0 },  // zStep
        { 'D', 1, 0 },  // e0Step
        { 'D', 14, 0 }, // cpuFanPwm
    };
    int n = 8;
    if (alt) {
        want[n++] = (pin_level_t){ 'D', 7, 0 }; // xStep_pin_d7
        want[n++] = (pin_level_t){ 'D', 5, 0 }; // yStep_pin_d5
        want[n++] = (pin_level_t){ 'A', 0, 0 }; // buzzer_pin_a0
    } else {
        want[n++] = (pin_level_t){ 'A', 0, 0 }; // xStep_pin_a0
        want[n++] = (pin_level_t){ 'A', 3, 0 }; // yStep_pin_a3
        want[n++] = (pin_level_t){ 'D', 5, 0 }; // buzzer_pin_d5
    }
    want[n++] = mux ? (pin_level_t){ 'E', 9, 0 }  // sideLed_LcdSelector_pin_e9: front LEDs
                    : (pin_level_t){ 'E', 6, 0 }; // SPI4 MOSI (side strip data) idle
    expect_pins(name, want, n);
    for (size_t i = 0; i < sizeof xl_never / sizeof xl_never[0]; i++) {
        const GPIO_TypeDef *g = ports[xl_never[i].port - 'A'];
        CHECK(!((g->TOUCHED >> xl_never[i].pin) & 1), "%s: P%c%u touched", name, xl_never[i].port,
              xl_never[i].pin);
    }
    CHECK(bom_xl_alt_pinout(bom) == alt && bom_xl_led_mux(bom) == mux, "%s: BOM rules", name);
}

static void test_safe_state(void) {
    // xBuddy: hwio_pindef.h, the same for every BOM
    static const pin_level_t xbuddy[] = {
        { 'B', 1, 0 }, { 'B', 0, 0 }, { 'G', 10, 0 },                // heaters, HEATER_ENABLE
        { 'B', 9, 1 }, { 'B', 8, 1 }, { 'D', 10, 1 },                // stepper enables
        { 'G', 15, 1 }, { 'B', 5, 1 }, { 'F', 15, 1 }, { 'F', 12, 1 }, // TMC chip selects
        { 'G', 2, 0 },                                               // extension power
    };
    for (int p = 0; p < 7; p++) memset(ports[p], 0, sizeof(GPIO_TypeDef));
    set_bom(37);
    board_safe_state_xbuddy();
    expect_pins("xBuddy", xbuddy, sizeof xbuddy / sizeof xbuddy[0]);
    const int xb_pins = driven;
    CHECK(strcmp(board_describe_xbuddy(), "xBuddy, BOM 37") == 0, "describe: %s", board_describe_xbuddy());

    static const uint8_t boms[] = { 0, 4, 5, 8, 9, 10, 255 };
    int xl_min = 99, xl_max = 0;
    for (size_t i = 0; i < sizeof boms; i++) {
        xl_case(boms[i]);
        if (driven < xl_min) xl_min = driven;
        if (driven > xl_max) xl_max = driven;
    }
    set_bom(9);
    CHECK(strcmp(board_describe_xl(), "XLBuddy, BOM 9") == 0, "describe: %s", board_describe_xl());
    printf("safe state: xBuddy %d pins; XLBuddy %d-%d pins for BOM 0/4/5/8/9/10/255 (buzzer PD5 "
           "before BOM 9 except 4, LED mux from 9), none of the %zu forbidden pins\n",
           xb_pins, xl_min, xl_max, sizeof xl_never / sizeof xl_never[0]);
}

// ---------------------------------------------------------------------------
// Touch
// ---------------------------------------------------------------------------

// A 0.1 s tap on the right (x 380) or the left half (x 100, top: walks forward), then
// gap_ms without a finger.
static void tap_half(bool right, uint32_t gap_ms, bool menu) {
    fake_touch = (touch_point_t){right ? 380 : 100, 80, 0};
    fake_touching = true;
    run_ms(100, menu, false);
    fake_touching = false;
    run_ms(gap_ms, menu, false);
}

static void taps(int n, bool right_first, uint32_t gap_ms, bool menu) {
    for (int i = 0; i < n; i++) tap_half((i % 2 == 0) == right_first, gap_ms, menu);
}

static void test_touch(void) {
    input_init(true);
    run_ms(1000, false, false);

    // a tap on the right half = next weapon; the left half walks
    reset_counts();
    tap_half(true, 400, false);
    CHECK(weapons_seen == 1 && !gods_seen, "right tap: %d weapon change(s)", weapons_seen);
    tap_half(false, 400, false);
    CHECK(weapons_seen == 1 && (keys_seen & VK_UP), "left tap (top) does not walk forward");
    run_ms(1000, false, false);

    // the cheat: 40 taps by turns, 0.3 s apart (0.1 s finger + 0.2 s gap)
    reset_counts();
    taps(39, true, 200, false);
    CHECK(gods_seen == 0, "39 taps: god mode toggled already");
    taps(1, false, 200, false);
    CHECK(gods_seen == 1, "40 taps by turns: god mode toggled %d times", gods_seen);
    CHECK(weapons_seen == 20, "40 taps: %d weapon changes, want 20", weapons_seen);
    taps(40, true, 200, false); // the next 40 taps: off again (the engine toggles)
    CHECK(gods_seen == 2, "80 taps by turns: god mode toggled %d times", gods_seen);
    run_ms(1000, false, false);

    // the left half first works too
    reset_counts();
    taps(40, false, 200, false);
    CHECK(gods_seen == 1, "40 taps starting on the left: %d toggles", gods_seen);
    run_ms(1000, false, false);

    // too slow: 0.55 s from tap to tap
    reset_counts();
    taps(60, true, 450, false);
    CHECK(gods_seen == 0, "slow taps toggled god mode");
    run_ms(1000, false, false);

    // the same half twice starts again: 20, then 2 on the right, then 38 by turns
    reset_counts();
    taps(20, true, 200, false);   // R L ... L
    tap_half(true, 200, false);   // R: 21
    tap_half(true, 200, false);   // R again: starts again at 1
    taps(38, false, 200, false);  // L R ...: 39
    CHECK(gods_seen == 0, "the same half twice did not start the count again");
    tap_half(false, 200, false);  // 40
    CHECK(gods_seen == 1, "40 taps after the restart: %d toggles", gods_seen);
    run_ms(1000, false, false);

    // in a menu nothing counts, and a menu in between starts the count again
    reset_counts();
    taps(40, true, 200, true);
    CHECK(gods_seen == 0 && weapons_seen == 0, "taps in a menu: %d toggles, %d weapons", gods_seen,
          weapons_seen);
    taps(30, true, 200, false);
    taps(2, true, 200, true);
    taps(10, true, 200, false);
    CHECK(gods_seen == 0, "a menu in between did not start the count again");
    run_ms(1000, false, false);
    fake_touching = false;
}

int main(void) {
    test_knob();
    test_touch();
    test_fans();
    test_leds();
    test_safe_state();
    if (failures) { printf("%d check(s) failed\n", failures); return 1; }
    printf("OK: knob, touch, fan, LED and safe state logic\n");
    return 0;
}
