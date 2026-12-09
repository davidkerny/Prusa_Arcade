// Weapon sounds made on the fly, like prusa_quake's. See sfx_synth.h.
#include "sfx_synth.h"

// SWEEP: a straight glide from tone a to tone b. NOISE: the same glide with every tone off
// by -6..+6 quarter tones at random, a crack or a bang (prusa_quake's formula). Tone i is
// 175 Hz * 2^((i-1)/24), a tone lasts 1/140 s.
enum { SWEEP, NOISE };
typedef struct { uint8_t len, a, b, kind; } synth_t;

static const synth_t synth[SYNTH_COUNT] = {
    [SYNTH_PISTOL]        = { 8, 72, 32, NOISE}, // 57 ms: the chaingun's shots stay apart
    [SYNTH_SHOTGUN]       = {12, 60, 20, NOISE}, // prusa_quake's shotgun
    [SYNTH_SUPER_SHOTGUN] = {18, 56, 14, NOISE}, // and its super shotgun
    [SYNTH_ROCKET]        = {14, 40, 70, SWEEP}, // a rising whoosh, prusa_quake's rocket
    [SYNTH_EXPLOSION]     = {30, 40,  2, NOISE}, // a falling rumble, prusa_quake's explosion
    [SYNTH_PLASMA]        = { 4, 96, 72, SWEEP}, // a short zap, like prusa_quake's nailgun
    [SYNTH_BFG]           = {56, 30, 100, SWEEP}, // 400 ms charging up
    [SYNTH_PUNCH]         = { 6, 40, 16, NOISE}, // a thud
};

uint32_t sfx_synth(int effect, uint8_t *out, uint32_t max) {
    static uint32_t rnd = 12345;
    if (effect <= SYNTH_NONE || effect >= SYNTH_COUNT || max < 5) return 0;
    const synth_t *s = &synth[effect];
    int n = s->len;
    if ((uint32_t)n > max - 4) n = (int)(max - 4);
    const int a = s->a, b = s->b;
    for (int i = 0; i < n; i++) {
        int t;
        if (s->kind == NOISE) {
            rnd = rnd * 1103515245u + 12345u;
            t = a + (b - a) * i / n + (int)((rnd >> 16) % 13) - 6;
        } else {
            t = a + (b - a) * i / (n > 1 ? n - 1 : 1);
        }
        out[4 + i] = (uint8_t)(t < 1 ? 1 : t > 127 ? 127 : t);
    }
    out[0] = out[1] = 0; // format 0
    out[2] = (uint8_t)n;
    out[3] = 0;
    return 4u + (uint32_t)n;
}
