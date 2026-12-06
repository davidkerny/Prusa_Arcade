// Renders what the xBuddy speaker gets into a WAV file: the music player and the
// PC speaker effects of platform/xbuddy/audio.c run unchanged, TIM2 is a plain struct.
//   preview in.mid out.wav seconds [effect.lmp every_ms]
//   preview in.mid out.wav seconds fanfare at_ms
// effect.lmp = a DP* lump (e.g. DPPISTOL), played every every_ms over the music.
// fanfare = audio.c's fanfare, started at at_ms. in.mid = "-": no music; out.wav = "-": no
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

static size_t load(const char *path, uint8_t *buf, size_t max) {
    FILE *f = fopen(path, "rb");
    if (!f) { perror(path); exit(1); }
    const size_t n = fread(buf, 1, max, f);
    fclose(f);
    return n;
}

int main(int argc, char **argv) {
    if (argc != 4 && argc != 6) {
        fprintf(stderr, "usage: preview in.mid out.wav seconds [effect.lmp every_ms | fanfare at_ms]\n");
        return 1;
    }
    static uint8_t midi[1 << 20], fx[4096];
    const bool song = strcmp(argv[1], "-") != 0;
    const size_t len = song ? load(argv[1], midi, sizeof(midi)) : 0;
    const int seconds = atoi(argv[3]);
    size_t fx_len = 0;
    long fx_every = 0, fanfare_at = -1;
    if (argc == 6 && !strcmp(argv[4], "fanfare")) {
        fanfare_at = atol(argv[5]);
    } else if (argc == 6) {
        fx_len = load(argv[4], fx, sizeof(fx));
        fx_every = atol(argv[5]);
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
            if (fx_every && ms % fx_every == fx_every / 2) sfx_play(fx, (uint32_t)fx_len, 15);
            if (ms == fanfare_at) fanfare_play(15);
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
