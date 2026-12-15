// Doom music and weapon sounds on the printer's beeper: PA0 = TIM2_CH1 PWM (xBuddy, and XL
// from board BOM 9); older XL boards: PD5, driven from the TIM2 interrupt (audio.c).
//
// Music: the WAD's music lumps (D_*) are type-0 MIDI after tools/gba_wad.py. A small
// MIDI player runs in the 1 ms SysTick and the speaker plays one square wave at the
// highest sounding note: TIM2 period = 84 MHz / f with 50 % duty, exactly how the
// official firmware beeps at its loudest setting. Everything plays 2 octaves higher
// (the speaker can't do bass). Songs loop until stopped.
//
// Effects: Doom's own PC speaker sounds (DP* lumps, one tone per 1/140 s). While one
// plays, the music keeps its time silently and comes back when the effect ends.
//
// Fanfare: a fixed tune (audio.c) played once over everything: the music waits and goes
// on where it was, effects are skipped until it is over.
#pragma once

#include <stdbool.h>
#include <stdint.h>

void audio_init(void);
void audio_silence(void);     // quiet now and for good (fault path, reboot)
void audio_tick_1ms(void);    // from SysTick

void music_start(const uint8_t *midi, uint32_t len); // loops until music_stop()
void music_stop(void);
void music_pause(bool paused);
void music_set_volume(int volume); // 0..15 (Doom's music volume)
bool music_is_playing(void);

// dp = a DP* lump: u16 format (0), u16 sample count, then one tone index per sample.
void sfx_play(const uint8_t *dp, uint32_t len, int volume); // volume 0..15

void fanfare_play(int volume); // volume 0..15, about 4 s
