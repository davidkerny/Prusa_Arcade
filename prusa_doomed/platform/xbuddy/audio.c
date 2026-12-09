// MIDI player, square-wave synth and PC speaker effects for the xLCD speaker. See audio.h.
#include "audio.h"

#include <math.h>
#include <string.h>

#include "board.h"
#if XB_XL
#include "otp.h"
#endif

#define TIM_CLK_HZ   84000000u   // TIM2 kernel clock (APB1 42 MHz x2)
// The speaker can't do bass: play everything 2 octaves higher (keeps the melody's
// shape), then fold only what is still very low, and keep the top below 4.8 kHz.
#ifndef MUSIC_TRANSPOSE
#define MUSIC_TRANSPOSE 24
#endif
#define MIN_FREQ     200.0f
#define MAX_FREQ     4800.0f
#define TONE_GAP_MS  12          // short silence when the same pitch is struck again
#define ARP_ATTACK_MS 60         // a new chord: its top note alone first
#define ARP_STEP_MS  20          // then its notes in turn, 50 a second
#define ARP_NOTES    3           // at most a chord's 3 highest notes
#define NVOICES      8
#define DRUM_CH      9           // MIDI percussion: a single square wave can't play it
#define SFX_RATE     140         // PC speaker effects: samples per second

// Notes currently sounding. The envelope only decides how long a released note
// still counts; the output is always one full square wave.
typedef struct {
    uint32_t arr;   // timer period for this note (TIM2 is 32 bit)
    uint16_t amp;   // 0 = silent
    uint16_t level; // amplitude at note-on
    uint8_t ch, note;
    bool held;      // key down (false = releasing)
    uint32_t age;
} voice_t;

static voice_t voices[NVOICES];
static uint32_t voice_clock;
static uint8_t ch_volume[16];

static volatile uint8_t master = 15; // 0..15
static uint32_t tone_arr_now;        // period currently in TIM2 for the music, 0 = none
static uint32_t tone_age_now;
static uint8_t tone_gap;

static bool silenced; // audio_silence(): nothing plays any more

static int8_t fanfare_step = -1; // tone of the fanfare playing now, -1 = no fanfare
static uint16_t fanfare_ms;      // ms into that tone's quarter second
static uint8_t fanfare_vol;      // 0..15

// ---------------------------------------------------------------------------
// Hardware: TIM2 CH1 PWM, period = 84 MHz / f, duty = volume.
// xBuddy, and XL boards from BOM 9 (and BOM 4): the PWM goes out on PA0 (AF1).
// Older XL boards have the buzzer on PD5, which no timer channel reaches (and PA0 is the
// X stepper's STEP input there): TIM2 runs the same PWM inside and its interrupt copies
// it to PD5, high at the update and low at the compare match.
// ---------------------------------------------------------------------------

#if XB_XL
static bool soft_pwm; // older XL board: PD5 follows TIM2 in TIM2_IRQHandler
#endif

static void speaker_tone(uint32_t arr, uint32_t vol15) {
    // vol15 = 0..15: 15 = 50 % duty, the most a square wave can do
    TIM2->ARR = arr;
    TIM2->CCR1 = arr * vol15 / 30u;
}

static void speaker_off(void) {
    TIM2->CCR1 = 0;
}

static uint32_t note_arr(uint8_t note) {
    float f = 440.0f * powf(2.0f, (float)(note + MUSIC_TRANSPOSE - 69) / 12.0f);
    while (f < MIN_FREQ) f *= 2.0f;
    while (f > MAX_FREQ) f *= 0.5f;
    return (uint32_t)(TIM_CLK_HZ / f - 1.0f);
}

void audio_init(void) {
    RCC->APB1ENR |= RCC_APB1ENR_TIM2EN;
    __DSB();

    for (int c = 0; c < 16; c++) ch_volume[c] = 100;

    // TIM2 CH1 PWM on PA0 (AF1), output low while CCR1 = 0
    TIM2->CR1 = 0;
    TIM2->PSC = 0;
    TIM2->ARR = TIM_CLK_HZ / 1000u - 1;
    TIM2->CCR1 = 0;
    TIM2->CCMR1 = (6u << TIM_CCMR1_OC1M_Pos) | TIM_CCMR1_OC1PE; // PWM mode 1, preload
    TIM2->CCER = TIM_CCER_CC1E;
    TIM2->EGR = TIM_EGR_UG;
    TIM2->CR1 = TIM_CR1_ARPE | TIM_CR1_CEN;
#if XB_XL
    if (!bom_xl_alt_pinout(board_bom_id())) {
        // PD5 is a low output already (board_safe_state); PA0 stays the X STEP output.
        soft_pwm = true;
        TIM2->DIER = TIM_DIER_UIE | TIM_DIER_CC1IE;
        NVIC_SetPriority(TIM2_IRQn, 1);
        NVIC_EnableIRQ(TIM2_IRQn);
        return;
    }
#endif
    pin_clr(GPIOA, 0);
    pin_setup(GPIOA, 0, PIN_AF, 1);
}

#if XB_XL
void TIM2_IRQHandler(void) {
    const uint32_t sr = TIM2->SR;
    TIM2->SR = ~(sr & (TIM_SR_UIF | TIM_SR_CC1IF)); // rc_w0: clears just these two
    if ((sr & TIM_SR_UIF) && TIM2->CCR1) pin_set(GPIOD, 5);
    if (sr & TIM_SR_CC1IF) pin_clr(GPIOD, 5); // CCR1 = 0 matches at the update: stays low
}
#endif

void audio_silence(void) {
    silenced = true;
    speaker_off();
#if XB_XL
    if (soft_pwm) {
        NVIC_DisableIRQ(TIM2_IRQn);
        TIM2->DIER = 0;
        pin_clr(GPIOD, 5);
    }
#endif
}

// ---------------------------------------------------------------------------
// Voices
// ---------------------------------------------------------------------------

static void all_notes_off(void) {
    for (int i = 0; i < NVOICES; i++) {
        voices[i].amp = 0;
        voices[i].held = false;
    }
}

static void voice_start(uint8_t ch, uint8_t note, uint32_t lvl) {
    int slot = -1;
    uint32_t oldest = 0xFFFFFFFFu;
    for (int i = 0; i < NVOICES; i++) {
        voice_t *v = &voices[i];
        if (v->ch == ch && v->note == note && v->amp) { slot = i; break; } // retrigger
        if (!v->amp) { slot = i; oldest = 0; continue; }
        if (oldest && v->age < oldest) { oldest = v->age; slot = i; }
    }
    voice_t *v = &voices[slot];
    v->ch = ch;
    v->note = note;
    v->arr = note_arr(note);
    v->level = (uint16_t)lvl;
    v->held = true;
    v->age = ++voice_clock;
    v->amp = (uint16_t)(lvl ? lvl : 1);
}

static void note_on(uint8_t ch, uint8_t note, uint8_t vel) {
    note &= 0x7F;
    if (ch == DRUM_CH || !vel) return;
    voice_start(ch, note, (uint32_t)vel * ch_volume[ch] * 380u / (127u * 127u));
}

static void note_off(uint8_t ch, uint8_t note) {
    for (int i = 0; i < NVOICES; i++)
        if (voices[i].held && voices[i].ch == ch && voices[i].note == (note & 0x7F))
            voices[i].held = false;
}

static void envelopes_1ms(void) {
    for (int i = 0; i < NVOICES; i++) {
        voice_t *v = &voices[i];
        uint32_t a = v->amp;
        if (!a) continue;
        if (v->held) {
            const uint32_t sustain = v->level * 2u / 5u;
            if (a > sustain) a -= (a - sustain + 255) >> 8;
        } else {
            a -= (a + 7) >> 3; // fast release
            if (a < 3) a = 0;
        }
        v->amp = (uint16_t)a;
    }
}

// The notes to play now into chord[], highest first: the held ones, one per pitch class
// (an octave doubling adds nothing to one square wave), at most ARP_NOTES. With none held,
// the highest note still sounding after its release.
static int chord_now(uint8_t chord[ARP_NOTES]) {
    int n = 0;
    for (int pass = 0; pass < 2 && !n; pass++) { // 0: held notes, 1: released ones
        const int max = pass ? 1 : ARP_NOTES;
        for (; n < max; n++) {
            int best = -1;
            for (int i = 0; i < NVOICES; i++) {
                const voice_t *v = &voices[i];
                if (v->amp < 8 || v->held != (pass == 0)) continue;
                bool taken = false;
                for (int k = 0; k < n; k++)
                    if (voices[chord[k]].note % 12 == v->note % 12) taken = true;
                if (taken) continue;
                if (best < 0 || v->arr < voices[best].arr || (v->arr == voices[best].arr && v->age > voices[best].age))
                    best = i;
            }
            if (best < 0) break;
            chord[n] = (uint8_t)best;
        }
    }
    return n;
}

static uint8_t arp_voice[ARP_NOTES]; // the chord playing now: its voices, highest first,
static uint32_t arp_age[ARP_NOTES];  // and their note-on times (a struck again note = new chord)
static uint8_t arp_count, arp_pos, arp_ms;
static bool arp_running;             // the attack is over: the notes in turn

static void tone_update_1ms(void) {
    const uint8_t vol = fanfare_step >= 0 ? fanfare_vol : master;
    uint8_t chord[ARP_NOTES];
    const int n = chord_now(chord);
    if (!n || !vol) {
        speaker_off();
        tone_arr_now = 0;
        tone_age_now = 0;
        tone_gap = 0;
        arp_count = 0;
        return;
    }
    // A single note plays as it is. A chord plays its top note first (the melody in most
    // Doom tracks), then its notes in turn: the speaker plays one note at a time, so the
    // harmony comes as fast broken chords, like the Wolfenstein 3D music's arpeggios. Fast
    // melodies stay clean; a new chord starts again from its top note.
    bool same = n == arp_count;
    for (int k = 0; same && k < n; k++)
        same = arp_voice[k] == chord[k] && arp_age[k] == voices[chord[k]].age;
    if (!same) {
        arp_count = (uint8_t)n;
        for (int k = 0; k < n; k++) {
            arp_voice[k] = chord[k];
            arp_age[k] = voices[chord[k]].age;
        }
        arp_pos = 0;
        arp_ms = 0;
        arp_running = false;
    } else if (++arp_ms >= (arp_running ? ARP_STEP_MS : ARP_ATTACK_MS)) {
        arp_ms = 0;
        arp_running = true;
        if (++arp_pos >= n) arp_pos = 0;
    }
    const voice_t *v = &voices[chord[arp_pos]];
    if (v->age != tone_age_now) { // a new note took over
        if (v->arr == tone_arr_now) tone_gap = TONE_GAP_MS; // same pitch again: re-articulate
        tone_age_now = v->age;
    }
    if (tone_gap) {
        tone_gap--;
        speaker_off();
        return;
    }
    tone_arr_now = v->arr;
    speaker_tone(v->arr, vol);
}

// ---------------------------------------------------------------------------
// MIDI (type 0) player
// ---------------------------------------------------------------------------

static const uint8_t *m_track, *m_pos, *m_end;
static uint32_t m_tempo = 500000, m_division = 70;
static int64_t m_wait_us, m_elapsed_us;
static uint8_t m_running;
static bool m_playing, m_paused;

static uint32_t read_vlq(void) {
    uint32_t v = 0;
    for (int i = 0; i < 4 && m_pos < m_end; i++) {
        const uint8_t b = *m_pos++;
        v = (v << 7) | (b & 0x7F);
        if (!(b & 0x80)) break;
    }
    return v;
}

static void read_delta(void) {
    const uint32_t delta = m_pos < m_end ? read_vlq() : 0;
    m_wait_us = (int64_t)delta * m_tempo / (m_division ? m_division : 70);
}

static void track_restart(void) {
    // End of the song: start again from the top. The caller reads the first delta.
    all_notes_off();
    for (int c = 0; c < 16; c++) ch_volume[c] = 100;
    m_pos = m_track;
    m_running = 0;
    m_tempo = 500000;
}

static void midi_event(void) {
    if (m_pos >= m_end) { track_restart(); return; }
    uint8_t status = *m_pos;
    if (status & 0x80) m_pos++; else status = m_running; // running status
    if (!(status & 0x80)) { track_restart(); return; }   // corrupt data

    const uint8_t ch = status & 0x0F;
    switch (status & 0xF0) {
    case 0x80: { const uint8_t n = m_pos[0]; m_pos += 2; note_off(ch, n); m_running = status; break; }
    case 0x90: {
        const uint8_t n = m_pos[0], vel = m_pos[1];
        m_pos += 2;
        if (vel) note_on(ch, n, vel); else note_off(ch, n);
        m_running = status;
        break;
    }
    case 0xA0: m_pos += 2; m_running = status; break;
    case 0xB0: {
        const uint8_t cc = m_pos[0], val = m_pos[1];
        m_pos += 2;
        if (cc == 7) ch_volume[ch] = val;
        else if (cc == 120 || cc == 123) all_notes_off();
        else if (cc == 121) ch_volume[ch] = 100;
        m_running = status;
        break;
    }
    case 0xC0: m_pos += 1; m_running = status; break;
    case 0xD0: m_pos += 1; m_running = status; break;
    case 0xE0: m_pos += 2; m_running = status; break;
    default:
        if (status == 0xFF) {
            const uint8_t type = *m_pos++;
            const uint32_t len = read_vlq();
            if (type == 0x2F) { track_restart(); return; } // end of track
            if (type == 0x51 && len == 3) m_tempo = ((uint32_t)m_pos[0] << 16) | (m_pos[1] << 8) | m_pos[2];
            m_pos += len;
        } else if (status == 0xF0 || status == 0xF7) {
            m_pos += read_vlq();
        }
        break; // system messages don't change running status (good enough here)
    }
}

static void midi_tick_1ms(void) {
    if (!m_playing || m_paused) return;
    m_elapsed_us += 1000;
    // At most 64 events per millisecond, so even a broken song can't hog the CPU.
    for (int guard = 0; guard < 64 && m_elapsed_us >= m_wait_us; guard++) {
        m_elapsed_us -= m_wait_us;
        midi_event();
        read_delta();
    }
}

static uint32_t be32(const uint8_t *p) { return ((uint32_t)p[0] << 24) | (p[1] << 16) | (p[2] << 8) | p[3]; }

void music_start(const uint8_t *midi, uint32_t len) {
    __disable_irq();
    m_playing = false;
    fanfare_step = -1;
    all_notes_off();
    for (int c = 0; c < 16; c++) ch_volume[c] = 100;
    if (midi && len >= 26 && !memcmp(midi, "MThd", 4) && !memcmp(midi + 14, "MTrk", 4)) {
        const uint32_t division = ((uint32_t)midi[12] << 8) | midi[13];
        const uint32_t tlen = be32(midi + 18);
        m_track = midi + 22;
        m_end = m_track + (tlen < len - 22 ? tlen : len - 22);
        m_division = (division & 0x8000) ? 70 : division; // SMPTE timing: not used by Doom
        m_pos = m_track;
        m_running = 0;
        m_tempo = 500000;
        m_paused = false;
        m_elapsed_us = 0;
        read_delta();
        m_playing = m_end - m_track >= 4;
    }
    __enable_irq();
}

void music_stop(void) {
    __disable_irq();
    m_playing = false;
    fanfare_step = -1;
    all_notes_off();
    __enable_irq();
}

void music_pause(bool paused) {
    __disable_irq();
    m_paused = paused;
    if (paused) all_notes_off();
    __enable_irq();
}

bool music_is_playing(void) { return m_playing; }

void music_set_volume(int volume) {
    master = (uint8_t)(volume < 0 ? 0 : volume > 15 ? 15 : volume);
}

// ---------------------------------------------------------------------------
// PC speaker effects
// ---------------------------------------------------------------------------

static const uint8_t *sfx_pos, *sfx_end; // sfx_pos = NULL: no effect playing
static uint32_t sfx_acc;
static uint8_t sfx_vol;

static void sfx_sample(void) {
    // Tone index i -> the PC timer divisor of vanilla Doom: 1193181 / divisor = 175 Hz
    // at i = 1, a quarter tone higher per step (6.6 kHz at 127). 0 = silence.
    const uint8_t i = *sfx_pos;
    if (i == 0 || i > 127 || !sfx_vol) {
        speaker_off();
        return;
    }
    const float f = 175.0f * exp2f((float)(i - 1) / 24.0f);
    speaker_tone((uint32_t)(TIM_CLK_HZ / f - 1.0f), sfx_vol);
}

void sfx_play(const uint8_t *dp, uint32_t len, int volume) {
    if (!dp || len < 5 || dp[0] != 0 || dp[1] != 0) return; // format 0 only
    if (fanfare_step >= 0) return; // the fanfare has the speaker
    if (volume <= 0) return;       // muted: the music keeps the speaker
    uint32_t n = (uint32_t)dp[2] | ((uint32_t)dp[3] << 8);
    if (n > len - 4) n = len - 4;
    if (!n) return;
    __disable_irq();
    sfx_pos = dp + 4;
    sfx_end = sfx_pos + n;
    sfx_acc = 0;
    sfx_vol = (uint8_t)(volume < 0 ? 0 : volume > 15 ? 15 : volume);
    if (!silenced) sfx_sample();
    __enable_irq();
}

// true while an effect owns the speaker
static bool sfx_tick_1ms(void) {
    if (!sfx_pos) return false;
    sfx_acc += SFX_RATE;
    if (sfx_acc >= 1000u) {
        sfx_acc -= 1000u;
        if (++sfx_pos >= sfx_end) {
            sfx_pos = 0;
            tone_arr_now = 0; // the music sets its own period again
            tone_age_now = 0;
            return false;
        }
        sfx_sample();
    }
    return true;
}

// ---------------------------------------------------------------------------
// Fanfare: a tune played once, over everything else. The music waits (its time stands
// still) and goes on where it was; weapon sounds are skipped meanwhile. The tones go
// through the music's voices, so it sounds like a song played by the MIDI player.
// ---------------------------------------------------------------------------

// Every tone a quarter of a second, 0 = a rest. MIDI note numbers as written; like the
// music they sound 2 octaves higher (F#3 = 54 plays as F#5, 740 Hz).
static const uint8_t fanfare_notes[] = {
    54, 54, 53, 54, 56, 59, 58, 56, // F#3 F#3 F3 F#3 G#3 B3 A#3 G#3
    54, 53, 49, 49, 54, 54, 54, 0,  // F#3 F3 C#3 C#3 F#3 F#3 F#3, rest
    49,                             // C#3
};
#define FANFARE_SLOT_MS 250
#define FANFARE_HELD_MS 225 // then released: repeated tones stay apart
#define FANFARE_LEVEL   (112u * 100u * 380u / (127u * 127u)) // note_on() at velocity 112
#define FANFARE_CH      0

void fanfare_play(int volume) {
    __disable_irq();
    sfx_pos = 0;     // an effect playing now stops
    all_notes_off(); // the music's notes; its time stands still until the end
    tone_arr_now = 0;
    tone_age_now = 0;
    fanfare_vol = (uint8_t)(volume < 0 ? 0 : volume > 15 ? 15 : volume);
    fanfare_step = 0;
    fanfare_ms = 0;
    if (fanfare_notes[0]) voice_start(FANFARE_CH, fanfare_notes[0], FANFARE_LEVEL); // sounds from the next tick
    __enable_irq();
}

// Timed like the MIDI player: a tick first moves the time on by 1 ms, then plays what
// is due. So the tones come out exactly as in the approved preview, which the MIDI
// player played (the first quarter second is 1 ms shorter, as there).
static void fanfare_tick_1ms(void) {
    if (m_paused) return; // the menu is open: the fanfare waits too
    if (++fanfare_ms == FANFARE_SLOT_MS) {
        fanfare_ms = 0;
        if (++fanfare_step == (int)sizeof(fanfare_notes)) {
            fanfare_step = -1; // done: the music goes on with its next note
            all_notes_off();
            tone_arr_now = 0;
            tone_age_now = 0;
            return;
        }
    }
    const uint8_t note = fanfare_notes[fanfare_step];
    if (note && fanfare_ms == 0) voice_start(FANFARE_CH, note, FANFARE_LEVEL);
    if (note && fanfare_ms == FANFARE_HELD_MS) note_off(FANFARE_CH, note);
}

void audio_tick_1ms(void) {
    if (fanfare_step >= 0) fanfare_tick_1ms();
    else midi_tick_1ms(); // the music keeps time even under an effect
    envelopes_1ms();
    if (silenced) return;
    if (sfx_tick_1ms()) return;
    tone_update_1ms();
}
