// Beeper + AY-3-8912. See sound.h.
#include "sound.h"

#include <string.h>

#include "zx.h"

#define MAX_FRAME_SAMPLES 640

// ---------------------------------------------------------------------------
// Ring buffer (single producer: main loop, single consumer: audio interrupt)
// ---------------------------------------------------------------------------

static uint8_t ring[SND_RING];
static volatile uint32_t ring_wr, ring_rd;

uint32_t sound_buffered(void) { return ring_wr - ring_rd; }

uint32_t sound_pop(uint8_t *dst, uint32_t n) {
    const uint32_t avail = ring_wr - ring_rd;
    if (n > avail)
        n = avail;
    uint32_t rd = ring_rd;
    for (uint32_t i = 0; i < n; i++)
        dst[i] = ring[(rd + i) & (SND_RING - 1)];
    __asm volatile("" ::: "memory");
    ring_rd = rd + n;
    return n;
}

void sound_flush(void) { ring_rd = ring_wr; }

static void ring_push(uint8_t v) {
    if (ring_wr - ring_rd >= SND_RING)
        return; // full: drop (the main loop paces itself on the fill level)
    ring[ring_wr & (SND_RING - 1)] = v;
    __asm volatile("" ::: "memory"); // the sample is in the ring before the index moves
    ring_wr++;
}

// ---------------------------------------------------------------------------
// Frame sample timeline
// ---------------------------------------------------------------------------

static uint32_t samples_per_t_q16; // samples per T-state, 16.16

static uint16_t beep_acc[MAX_FRAME_SAMPLES + 1]; // speaker-on T-states (weighted) per sample
static uint8_t beep_level;                       // 0..4: speaker bit = 3, mic bit = 1
static uint32_t beep_t;                          // integrated up to this T-state

static int32_t ay_out[MAX_FRAME_SAMPLES + 1];    // AY output per sample, Q15 (0..32767*3)
static uint32_t ay_done;                          // samples rendered this frame

static uint8_t volume = 7;
static bool ay_on;

// DC blocker state
static int32_t hp_x, hp_y;

static inline uint32_t t_to_sample(uint32_t t) { return (uint32_t)(((uint64_t)t * samples_per_t_q16) >> 16); }

static void beep_integrate(uint32_t t1) {
    if (t1 <= beep_t)
        return;
    if (beep_level) {
        uint32_t t = beep_t;
        while (t < t1) {
            const uint32_t s = t_to_sample(t);
            if (s >= MAX_FRAME_SAMPLES)
                break;
            // first T-state of sample s+1
            uint32_t next = (uint32_t)((((uint64_t)(s + 1) << 16) + samples_per_t_q16 - 1) / samples_per_t_q16);
            if (next > t1)
                next = t1;
            if (next <= t)
                next = t + 1;
            beep_acc[s] += (uint16_t)((next - t) * beep_level);
            t = next;
        }
    }
    beep_t = t1;
}

// ---------------------------------------------------------------------------
// AY-3-8912
// ---------------------------------------------------------------------------

#define AY_CLOCK 1773400u // 128K: CPU clock / 2

static const uint16_t ay_vol[16] = { // Q15, logarithmic DAC
    0, 449, 672, 954, 1386, 2025, 2775, 4486, 5541, 8673, 11557, 14742, 18690, 22521, 27793, 32767,
};

static struct {
    uint8_t reg[16];
    uint8_t sel;
    uint16_t tone_cnt[3];
    uint8_t tone_out[3];
    uint16_t noise_cnt;
    uint32_t noise_lfsr;
    uint8_t noise_out;
    uint16_t env_cnt;
    int8_t env_step;   // 15..0
    uint8_t env_attack; // 0 or 15 (xor mask)
    bool env_hold, env_alt, env_holding;
    uint8_t env_vol;
    uint32_t tick_frac;  // 16.16 AY ticks (clock/16) per sample accumulator
} ay;

static uint32_t ay_ticks_per_sample_q16;

// Envelope as in MAME's ay8910.cpp: 16 steps, shapes without "continue" map to the
// equivalent continuing shape with hold.
static void env_restart(void) {
    const uint8_t shape = ay.reg[13] & 15;
    ay.env_attack = (shape & 4) ? 15 : 0;
    if (!(shape & 8)) {
        ay.env_hold = true;
        ay.env_alt = ay.env_attack != 0;
    } else {
        ay.env_hold = shape & 1;
        ay.env_alt = (shape & 2) != 0;
    }
    ay.env_step = 15;
    ay.env_holding = false;
    ay.env_cnt = 0;
    ay.env_vol = (uint8_t)(ay.env_step ^ ay.env_attack);
}

static void env_tick(void) {
    if (!ay.env_holding) {
        ay.env_step--;
        if (ay.env_step < 0) {
            if (ay.env_hold) {
                if (ay.env_alt)
                    ay.env_attack ^= 15;
                ay.env_holding = true;
                ay.env_step = 0;
            } else {
                if (ay.env_alt)
                    ay.env_attack ^= 15;
                ay.env_step &= 15;
            }
        }
    }
    ay.env_vol = (uint8_t)((ay.env_step & 15) ^ ay.env_attack);
}

// One tick at AY_CLOCK / 16.
static inline void ay_tick(void) {
    for (int c = 0; c < 3; c++) {
        uint16_t period = (uint16_t)(ay.reg[c * 2] | ((ay.reg[c * 2 + 1] & 0x0F) << 8));
        if (period == 0)
            period = 1;
        if (++ay.tone_cnt[c] >= period) {
            ay.tone_cnt[c] = 0;
            ay.tone_out[c] ^= 1;
        }
    }
    uint16_t np = ay.reg[6] & 0x1F;
    if (np == 0)
        np = 1;
    if (++ay.noise_cnt >= np * 2u) { // the noise generator runs at half the tone rate
        ay.noise_cnt = 0;
        const uint32_t bit = (ay.noise_lfsr ^ (ay.noise_lfsr >> 3)) & 1;
        ay.noise_lfsr = (ay.noise_lfsr >> 1) | (bit << 16);
        ay.noise_out = ay.noise_lfsr & 1;
    }
    uint16_t ep = (uint16_t)(ay.reg[11] | (ay.reg[12] << 8));
    if (ep == 0)
        ep = 1;
    if (++ay.env_cnt >= ep) { // one envelope step = 256 * EP / clock = EP tone ticks
        ay.env_cnt = 0;
        env_tick();
    }
}

static int32_t ay_sample(void) {
    int32_t sum = 0;
    const uint8_t mix = ay.reg[7];
    for (int c = 0; c < 3; c++) {
        const bool tone_off = (mix >> c) & 1, noise_off = (mix >> (c + 3)) & 1;
        const bool on = (tone_off || ay.tone_out[c]) && (noise_off || ay.noise_out);
        if (!on)
            continue;
        const uint8_t v = ay.reg[8 + c];
        sum += ay_vol[(v & 0x10) ? ay.env_vol : (v & 0x0F)];
    }
    return sum;
}

static void ay_render(uint32_t upto) {
    if (upto > MAX_FRAME_SAMPLES)
        upto = MAX_FRAME_SAMPLES;
    while (ay_done < upto) {
        if (ay_on) {
            ay.tick_frac += ay_ticks_per_sample_q16;
            uint32_t n = ay.tick_frac >> 16;
            ay.tick_frac &= 0xFFFF;
            while (n--)
                ay_tick();
            ay_out[ay_done] = ay_sample();
        } else {
            ay_out[ay_done] = 0;
        }
        ay_done++;
    }
}

void sound_ay_select(uint8_t reg) { ay.sel = reg & 0x0F; }

uint8_t sound_ay_read(void) { return ay.reg[ay.sel]; }

static const uint8_t ay_mask[16] = { 0xFF, 0x0F, 0xFF, 0x0F, 0xFF, 0x0F, 0x1F, 0xFF,
                                     0x1F, 0x1F, 0x1F, 0xFF, 0xFF, 0x0F, 0xFF, 0xFF };

void sound_ay_write(uint32_t t, uint8_t v) {
    ay_render(t_to_sample(t));
    ay.reg[ay.sel] = v & ay_mask[ay.sel];
    if (ay.sel == 13) {
        env_restart();
    }
}

void sound_ay_set_regs(const uint8_t regs[16], uint8_t selected) {
    for (int i = 0; i < 16; i++)
        ay.reg[i] = regs[i] & ay_mask[i];
    ay.sel = selected & 15;
    env_restart();
}

void sound_ay_get_regs(uint8_t regs[16], uint8_t *selected) {
    memcpy(regs, ay.reg, 16);
    *selected = ay.sel;
}

// ---------------------------------------------------------------------------
// Machine hooks
// ---------------------------------------------------------------------------

static void timing_update(void) {
    const uint32_t cpu_hz = zx.model == ZX_128K ? 3546900u : 3500000u;
    samples_per_t_q16 = (uint32_t)(((uint64_t)SND_RATE << 16) / cpu_hz);
    ay_ticks_per_sample_q16 = (uint32_t)(((uint64_t)(AY_CLOCK / 16u) << 16) / SND_RATE);
}

void sound_reset(void) {
    memset(beep_acc, 0, sizeof beep_acc);
    memset(&ay, 0, sizeof ay);
    ay.noise_lfsr = 1;
    ay.reg[7] = 0xFF;
    beep_level = 0;
    beep_t = 0;
    ay_done = 0;
    hp_x = hp_y = 0;
    ay_on = zx.model == ZX_128K;
    timing_update();
}

void sound_set_volume(uint8_t vol) { volume = vol > 10 ? 10 : vol; }
uint8_t sound_get_volume(void) { return volume; }
void sound_set_ay(bool on) { ay_on = on; }

void sound_beeper(uint32_t t, uint8_t ula_out) {
    beep_integrate(t);
    beep_level = (uint8_t)(((ula_out & 0x10) ? 3 : 0) + ((ula_out & 0x08) ? 1 : 0));
}

void sound_frame_end(uint32_t frame_len) {
    beep_integrate(frame_len);
    uint32_t n = t_to_sample(frame_len);
    if (n > MAX_FRAME_SAMPLES)
        n = MAX_FRAME_SAMPLES;
    ay_render(n);

    // T-states per sample (~112), times the maximum beeper weight 4
    const int32_t beep_full = (int32_t)((65536u * 4u) / samples_per_t_q16);
    for (uint32_t i = 0; i < n; i++) {
        // beeper: 0..32767, AY: 0..3*32767 -> mix to 0..65535 (Q16-ish)
        int32_t x = (int32_t)beep_acc[i] * 32767 / beep_full;
        if (x > 32767)
            x = 32767;
        x += ay_out[i] / 3;
        // DC blocker, pole 0.995 (~25 Hz at 31.25 kHz)
        const int32_t y = x - hp_x + (int32_t)(((int64_t)hp_y * 32604) >> 15);
        hp_x = x;
        hp_y = y;
        // half-wave: the speaker only gets pushed one way, never held on
        int32_t o = y > 0 ? y : 0;
        o = o * volume / 10; // 0..~32767
        o >>= 7;             // 0..255
        if (o > 255)
            o = 255;
        ring_push((uint8_t)o);
    }

    // carry the integration state into the next frame
    memset(beep_acc, 0, sizeof beep_acc);
    beep_t = 0;
    ay_done = 0;
}
