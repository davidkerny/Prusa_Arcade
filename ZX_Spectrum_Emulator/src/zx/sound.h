// Beeper and AY-3-8912 sound, rendered per frame into a ring of 8-bit samples.
//
// The output is unipolar (0 = speaker off): the platform turns a sample into a PWM duty
// cycle of at most 50 %, like the printer's own beeps. A DC blocker in front of it makes
// sure the speaker never sits at a constant non-zero level.
#pragma once

#include <stdbool.h>
#include <stdint.h>

#define SND_RATE 31250u // samples per second (PWM carrier frequency on the printer)
#define SND_RING 4096u  // ring size in samples, power of two

void sound_reset(void);
void sound_set_volume(uint8_t vol); // 0..10
uint8_t sound_get_volume(void);
void sound_set_ay(bool on);         // AY present (128K)

// Called by the machine (T-state within the current frame).
void sound_beeper(uint32_t t, uint8_t ula_out);
void sound_ay_select(uint8_t reg);
uint8_t sound_ay_read(void);
void sound_ay_write(uint32_t t, uint8_t v);
void sound_frame_end(uint32_t frame_len);

// AY register access for snapshots.
void sound_ay_set_regs(const uint8_t regs[16], uint8_t selected);
void sound_ay_get_regs(uint8_t regs[16], uint8_t *selected);

// Consumer side (audio interrupt).
uint32_t sound_buffered(void);
uint32_t sound_pop(uint8_t *dst, uint32_t n); // returns samples copied, rest is up to the caller
void sound_flush(void);
