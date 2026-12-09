// Weapon sounds made on the fly, like prusa_quake's (port/snd_beep.c): no samples, short
// square-wave tone sequences in Doom's PC speaker format, for sfx_play().
#pragma once
#include <stdint.h>

enum {
    SYNTH_NONE,
    SYNTH_PISTOL, // also the chaingun's shots
    SYNTH_SHOTGUN,
    SYNTH_SUPER_SHOTGUN,
    SYNTH_ROCKET,
    SYNTH_EXPLOSION,
    SYNTH_PLASMA,
    SYNTH_BFG,
    SYNTH_PUNCH,
    SYNTH_COUNT
};

#define SYNTH_MAX_LEN (4 + 64) // bytes sfx_synth() writes at most

// Writes the effect into out as a PC speaker lump (format 0: a 4-byte header, then one
// tone index per 1/140 s). Returns its length, 0 for none. A noisy effect is a bit
// different every time.
uint32_t sfx_synth(int effect, uint8_t *out, uint32_t max);
