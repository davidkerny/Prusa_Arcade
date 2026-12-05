// PC unit test of the printer-only logic that the engine test can't reach:
//   input.c: the knob (click = one action on release, hold 1 s = menu / back,
//            hold 10 s = quit question, double click = walk without touch),
//   fans.c:  BOM id from the OTP block, fan polarity, heatbreak PWM, print fan off.
// The sources are compiled unchanged against fake registers (tools/unit_test/fake).
//   make unit-test
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "board.h"
#include "fans.h"
#include "input.h"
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

static void fan_case(const char *name, const uint8_t *otp, int otp_len, int want_bom, bool want_inverted) {
    memset(fake_otp, 0xFF, sizeof(fake_otp));
    memcpy(fake_otp, otp, otp_len);
    memset(&fake_gpioe, 0, sizeof(fake_gpioe));
    g_ms = 0;
    fans_init();
    CHECK(board_bom_id() == want_bom, "%s: BOM %d, want %d", name, board_bom_id(), want_bom);
    CHECK((fake_gpioe.MODER & (1u << 9)) && (fake_gpioe.MODER & (1u << 11)), "%s: fan pins are outputs", name);
    const bool inv = want_inverted;
    long hb_on = 0, pf_on = 0, kick_on = 0;
    for (int ms = 0; ms < 11500; ms++) {
        g_ms = (uint32_t)ms;
        fans_tick_1ms();
        const bool hb = ((fake_gpioe.ODR >> 9) & 1) != inv;   // logical: true = fan driven
        const bool pf = ((fake_gpioe.ODR >> 11) & 1) != inv;
        if (ms < 1450) kick_on += hb;
        if (ms >= 1500 && ms < 11500) { hb_on += hb; pf_on += pf; }
    }
    CHECK(kick_on == 1450, "%s: full speed during the start kick (%ld of 1450 ms)", name, kick_on);
    CHECK(hb_on >= 3900 && hb_on <= 4100, "%s: heatbreak fan %ld.%ld %% (want 40 %%)", name, hb_on / 100, hb_on % 100);
    CHECK(pf_on == 0, "%s: print fan on for %ld ms (want off)", name, pf_on);
    fans_fault();
    const bool hb = ((fake_gpioe.ODR >> 9) & 1) != inv, pf = ((fake_gpioe.ODR >> 11) & 1) != inv;
    CHECK(hb && !pf, "%s: fault state = heatbreak on, print fan off", name);
    printf("fans %-28s BOM %3d %-8s heatbreak %ld.%02ld %%, print fan off\n", name, board_bom_id(),
           inv ? "inverted" : "normal", hb_on / 100, hb_on % 100);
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
    if (failures) { printf("%d check(s) failed\n", failures); return 1; }
    printf("OK: knob and fan logic\n");
    return 0;
}
