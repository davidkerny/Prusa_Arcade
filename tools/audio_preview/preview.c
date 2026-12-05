// Renders what the xBuddy speaker gets into a WAV file: the music player and the
// PC speaker effects of platform/xbuddy/audio.c run unchanged, TIM2 is a plain struct.
//   preview in.mid out.wav seconds [effect.lmp every_ms]
// effect.lmp = a DP* lump (e.g. DPPISTOL), played every every_ms over the music.
// Prints how much of each 10 s window has sound: a song that stops shows 0 %.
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

static size_t load(const char *path, uint8_t *buf, size_t max) {
    FILE *f = fopen(path, "rb");
    if (!f) { perror(path); exit(1); }
    const size_t n = fread(buf, 1, max, f);
    fclose(f);
    return n;
}

int main(int argc, char **argv) {
    if (argc != 4 && argc != 6) {
        fprintf(stderr, "usage: preview in.mid out.wav seconds [effect.lmp every_ms]\n");
        return 1;
    }
    static uint8_t midi[1 << 20], fx[4096];
    const size_t len = load(argv[1], midi, sizeof(midi));
    const int seconds = atoi(argv[3]);
    size_t fx_len = 0;
    long fx_every = 0;
    if (argc == 6) {
        fx_len = load(argv[4], fx, sizeof(fx));
        fx_every = atol(argv[5]);
    }

    audio_init();
    music_set_volume(15);
    music_start(midi, (uint32_t)len);
    if (!music_is_playing()) { fprintf(stderr, "player rejected the MIDI data\n"); return 1; }

    const long n = (long)seconds * FS;
    int16_t *out = malloc(sizeof(int16_t) * n);
    double phase = 0, dc = 0;
    long window_on = 0, ms = 0;
    for (long i = 0; i < n; i++) {
        if (i % (FS / 1000) == 0) {
            if (fx_every && ms % fx_every == fx_every / 2) sfx_play(fx, (uint32_t)fx_len, 15);
            audio_tick_1ms();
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

    FILE *f = fopen(argv[2], "wb");
    fwrite("RIFF", 1, 4, f); put32(f, 36 + n * 2); fwrite("WAVEfmt ", 1, 8, f);
    put32(f, 16); put16(f, 1); put16(f, 1); put32(f, FS); put32(f, FS * 2); put16(f, 2); put16(f, 16);
    fwrite("data", 1, 4, f); put32(f, n * 2);
    fwrite(out, 2, n, f);
    fclose(f);
    printf("%s: %d s\n", argv[2], seconds);
    return 0;
}
