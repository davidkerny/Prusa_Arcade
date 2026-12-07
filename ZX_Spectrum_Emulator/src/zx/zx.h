// ZX Spectrum 48K / 128K machine: memory, ULA ports, keyboard, joysticks, frame timing.
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "z80emu.h"
#include "zx_bus.h"

typedef enum { ZX_48K = 0, ZX_128K = 1 } zx_model_t;

// Keyboard matrix: key = row * 8 + bit. Rows follow the port high byte A8..A15.
enum {
    ZXK_CAPS = 0x00, ZXK_Z, ZXK_X, ZXK_C, ZXK_V,
    ZXK_A = 0x08, ZXK_S, ZXK_D, ZXK_F, ZXK_G,
    ZXK_Q = 0x10, ZXK_W, ZXK_E, ZXK_R, ZXK_T,
    ZXK_1 = 0x18, ZXK_2, ZXK_3, ZXK_4, ZXK_5,
    ZXK_0 = 0x20, ZXK_9, ZXK_8, ZXK_7, ZXK_6,
    ZXK_P = 0x28, ZXK_O, ZXK_I, ZXK_U, ZXK_Y,
    ZXK_ENTER = 0x30, ZXK_L, ZXK_K, ZXK_J, ZXK_H,
    ZXK_SPACE = 0x38, ZXK_SYM, ZXK_M, ZXK_N, ZXK_B,
    ZXK_NONE = 0xFF,
};

// Kempston joystick bits (port 0x1F, active high).
enum { KEMP_RIGHT = 1, KEMP_LEFT = 2, KEMP_DOWN = 4, KEMP_UP = 8, KEMP_FIRE = 16 };

// Frame timing of the two ULAs.
typedef struct {
    uint32_t frame;      // T-states per frame
    uint32_t line;       // T-states per scanline
    uint32_t first_line; // T-state where display line 0 starts (floating bus fetch)
    uint32_t top_line;   // scanline index of display line 0
} zx_timing_t;

#define ZX_BORDER_LOG 512 // border changes remembered per frame

typedef struct {
    Z80_STATE cpu;
    zx_model_t model;
    const zx_timing_t *tm;

    uint8_t *rom[2];   // 48K: rom[0] = 48 BASIC. 128K: rom[0] = editor, rom[1] = 48 BASIC
    uint8_t *bank[8];  // 16 KB RAM banks (48K uses 5, 2, 0)
    uint8_t port_7ffd;
    bool paging_locked;

    uint8_t ula_out;   // last value written to port 0xFE
    uint8_t border;
    uint8_t keyrow[8]; // active low, 5 bits per row
    uint8_t kempston;  // KEMP_* bits
    bool kempston_on;  // port 0x1F answers (else floating bus)

    bool mouse_on;     // Kempston mouse ports answer
    uint8_t mouse_x, mouse_y, mouse_buttons; // buttons: bit0 right, bit1 left (active low)

    uint32_t frame_count;
    int32_t frame_t;   // T-states carried into the current frame (overrun of the last one)
    uint32_t t0;       // frame T-state at the start of the running Z80Emulate() call
    uint32_t fe_reads; // port 0xFE reads this frame (tape loader detection)

    // Border changes during the frame, for per-line border colours.
    uint16_t border_n;
    uint32_t border_t[ZX_BORDER_LOG];
    uint8_t border_c[ZX_BORDER_LOG];
    uint8_t border_at_start; // colour at the start of the frame
} zx_t;

extern zx_t zx;

// Memory for the machine, provided by the platform (CCM / SRAM placement).
// rom: 32 KB (48K uses the first 16 KB); banks: 8 pointers to 16 KB each.
void zx_init(uint8_t *rom_mem, uint8_t *const banks[8]);
// Before zx_reset() the caller fills the ROM: zx.rom[0] = 48.rom (48K) or 128-0.rom (128K),
// zx.rom[1] = 128-1.rom (128K only).
void zx_reset(zx_model_t model);
void zx_set_7ffd(uint8_t v);
void zx_run_frame(void);

// Screen memory currently displayed (bank 5, or bank 7 on a 128K with bit 3 of 0x7FFD).
static inline const uint8_t *zx_screen(void) {
    return zx.bank[(zx.model == ZX_128K && (zx.port_7ffd & 0x08)) ? 7 : 5];
}

// Is the 48 BASIC ROM paged in at 0x0000 (tape trap, key injection)?
bool zx_rom48_paged(void);

// Keyboard helpers (matrix is rebuilt from all input sources every frame).
void zx_keys_clear(void);
void zx_key(uint8_t key, bool down);
