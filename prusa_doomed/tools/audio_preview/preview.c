// Renders what the xBuddy speaker gets into a WAV file: the music player and the
// PC speaker effects of platform/xbuddy/audio.c run unchanged, TIM2 is a plain struct.
//   preview in.mid out.wav seconds [fanfare at_ms | weapons at_ms]
// fanfare = audio.c's fanfare, started at at_ms. weapons = the shareware weapons as
// sfx_synth.c makes them, a 10 s round from at_ms on. in.mid = "-": no music; out.wav = "-": no
// WAV file (for the tone check below).
// Prints how much of each 10 s window has sound: a song that stops shows 0 %.
// Without music it lists every tone instead (start and end in ms, pitch), for a check
// against the fanfare that was approved by ear (tools/audio_preview/fanfare.txt).
// The WAV is the ideal square wave; the real speaker sounds tinnier.
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "audio.h"
#include "board.h"
#include "sfx_synth.h"

TIM_TypeDef fake_tim2;
RCC_TypeDef fake_rcc;
GPIO_TypeDef fake_gpioa;

#define FS 20000

static void put32(FILE *f, uint32_t v) { fwrite(&v, 4, 1, f); }
static void put16(FILE *f, uint16_t v) { fwrite(&v, 2, 1, f); }

// The speaker's period at this ms (0 = silent): prints a line whenever a tone ends.
static void tones(long ms, uint32_t arr) {
    static long start;
    static uint32_t now;
    if (arr == now) return;
    if (now) printf("tone %5ld-%5ld ms %5.0f Hz\n", start, ms, 84e6 / (now + 1.0));
    now = arr;
    start = ms;
}

// The weapons round: as the game fires them (Doom's tics are 1/35 s).
static const struct { int ms, effect; } weapons[] = {
    {0, SYNTH_PISTOL}, {400, SYNTH_PISTOL}, {800, SYNTH_PISTOL},    // pistol
    {1600, SYNTH_SHOTGUN}, {2600, SYNTH_SHOTGUN},                    // shotgun
    {3600, SYNTH_PISTOL}, {3714, SYNTH_PISTOL}, {3829, SYNTH_PISTOL}, // chaingun: a shot
    {3943, SYNTH_PISTOL}, {4057, SYNTH_PISTOL}, {4171, SYNTH_PISTOL}, // every 4 tics
    {4286, SYNTH_PISTOL}, {4400, SYNTH_PISTOL},
    {5400, SYNTH_ROCKET}, {6000, SYNTH_EXPLOSION},                   // rocket, its explosion
    {7000, SYNTH_ROCKET}, {7300, SYNTH_EXPLOSION},
    {8400, SYNTH_PUNCH}, {8900, SYNTH_PUNCH},                        // fist hits
};
#define WEAPONS_ROUND_MS 10000

static void weapons_at(long t) {
    static uint8_t buf[2][SYNTH_MAX_LEN];
    static int next;
    for (size_t i = 0; i < sizeof(weapons) / sizeof(weapons[0]); i++) {
        if (weapons[i].ms != t % WEAPONS_ROUND_MS) continue;
        uint8_t *b = buf[next];
        next ^= 1;
        sfx_play(b, sfx_synth(weapons[i].effect, b, sizeof(buf[0])), 15);
    }
}

static size_t load(const char *path, uint8_t *buf, size_t max) {
    FILE *f = fopen(path, "rb");
    if (!f) { perror(path); exit(1); }
    const size_t n = fread(buf, 1, max, f);
    fclose(f);
    return n;
}

int main(int argc, char **argv) {
    if (argc != 4 && argc != 6) {
        fprintf(stderr, "usage: preview in.mid out.wav seconds [fanfare at_ms | weapons at_ms]\n");
        return 1;
    }
    static uint8_t midi[1 << 20];
    const bool song = strcmp(argv[1], "-") != 0;
    const size_t len = song ? load(argv[1], midi, sizeof(midi)) : 0;
    const int seconds = atoi(argv[3]);
    long fanfare_at = -1, weapons_from = -1;
    if (argc == 6 && !strcmp(argv[4], "fanfare")) {
        fanfare_at = atol(argv[5]);
    } else if (argc == 6 && !strcmp(argv[4], "weapons")) {
        weapons_from = atol(argv[5]);
    } else if (argc == 6) {
        fprintf(stderr, "unknown mode %s\n", argv[4]);
        return 1;
    }

    audio_init();
    music_set_volume(15);
    if (song) {
        music_start(midi, (uint32_t)len);
        if (!music_is_playing()) { fprintf(stderr, "player rejected the MIDI data\n"); return 1; }
    }

    const long n = (long)seconds * FS;
    int16_t *out = malloc(sizeof(int16_t) * n);
    double phase = 0, dc = 0;
    long window_on = 0, ms = 0;
    for (long i = 0; i < n; i++) {
        if (i % (FS / 1000) == 0) {
            if (ms == fanfare_at) fanfare_play(15);
            if (weapons_from >= 0 && ms >= weapons_from) weapons_at(ms - weapons_from);
            audio_tick_1ms();
            if (!song) tones(ms, fake_tim2.CCR1 ? fake_tim2.ARR : 0);
            if (fake_tim2.CCR1) window_on++;
            if (++ms % 10000 == 0) {
                printf("%4ld-%4ld s: sound %3ld %%\n", ms / 1000 - 10, ms / 1000, window_on / 100);
                window_on = 0;
            }
        }
        const uint32_t arr = fake_tim2.ARR, ccr = fake_tim2.CCR1;
        const double freq = 84e6 / (arr + 1.0), duty = ccr / (arr + 1.0);
        phase += freq / FS;
        phase -= floor(phase);
        const double level = ccr ? (phase < duty ? 0.5 : 0) : 0;
        dc += (level - dc) * 0.002; // DC blocker, like the speaker's coupling
        double s = (level - dc) * 2.0 * 30000.0;
        if (s > 32767) s = 32767;
        if (s < -32768) s = -32768;
        out[i] = (int16_t)s;
    }
    if (!song) tones(ms, 0);

    if (!strcmp(argv[2], "-")) return 0;
    FILE *f = fopen(argv[2], "wb");
    fwrite("RIFF", 1, 4, f); put32(f, 36 + n * 2); fwrite("WAVEfmt ", 1, 8, f);
    put32(f, 16); put16(f, 1); put16(f, 1); put32(f, FS); put32(f, FS * 2); put16(f, 2); put16(f, 16);
    fwrite("data", 1, 4, f); put32(f, n * 2);
    fwrite(out, 2, n, f);
    fclose(f);
    printf("%s: %d s\n", argv[2], seconds);
    return 0;
}
