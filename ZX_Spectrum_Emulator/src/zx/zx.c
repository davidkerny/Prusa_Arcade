// ZX Spectrum 48K / 128K machine. See zx.h.
#include "zx.h"

#include <string.h>

#include "sound.h"
#include "tape.h"
#include "zx_bus.h"

zx_t zx;
uint8_t *zx_page[4];
unsigned zx_trap_pc = 0x0556; // LD-BYTES

// 48K: 69888 T per frame, 224 per line, display from line 64.
// 128K: 70908 T per frame, 228 per line, display from line 63.
// first_line = where the ULA fetches the first bitmap byte (floating bus).
static const zx_timing_t timing_48 = { 69888, 224, 14338, 64 };
static const zx_timing_t timing_128 = { 70908, 228, 14366, 63 };

void zx_init(uint8_t *rom_mem, uint8_t *const banks[8]) {
    memset(&zx, 0, sizeof zx);
    zx.rom[0] = rom_mem;
    zx.rom[1] = rom_mem + 0x4000;
    for (int i = 0; i < 8; i++)
        zx.bank[i] = banks[i];
    zx.tm = &timing_48;
    zx.kempston_on = true;
    for (int r = 0; r < 8; r++)
        zx.keyrow[r] = 0x1F;
}

static void map_48(void) {
    zx_page[0] = zx.rom[0];
    zx_page[1] = zx.bank[5];
    zx_page[2] = zx.bank[2];
    zx_page[3] = zx.bank[0];
}

void zx_set_7ffd(uint8_t v) {
    zx.port_7ffd = v;
    zx_page[0] = zx.rom[(v >> 4) & 1];
    zx_page[1] = zx.bank[5];
    zx_page[2] = zx.bank[2];
    zx_page[3] = zx.bank[v & 7];
    if (v & 0x20)
        zx.paging_locked = true;
}

bool zx_rom48_paged(void) {
    return zx.model == ZX_48K ? true : (zx_page[0] == zx.rom[1]);
}

void zx_reset(zx_model_t model) {
    zx.model = model;
    zx.tm = model == ZX_128K ? &timing_128 : &timing_48;
    for (int i = 0; i < 8; i++)
        memset(zx.bank[i], 0, 0x4000);
    zx.paging_locked = false;
    if (model == ZX_128K)
        zx_set_7ffd(0);
    else {
        zx.port_7ffd = 0x30;
        map_48();
    }
    Z80Reset(&zx.cpu);
    zx.ula_out = 0;
    zx.border = 7;
    zx.border_at_start = 7;
    zx.border_n = 0;
    zx.frame_t = 0;
    zx.frame_count = 0;
    zx.mouse_x = zx.mouse_y = 0;
    zx.mouse_buttons = 0xFF;
    sound_reset();
}

// ---------------------------------------------------------------------------
// Keyboard
// ---------------------------------------------------------------------------

void zx_keys_clear(void) {
    for (int r = 0; r < 8; r++)
        zx.keyrow[r] = 0x1F;
}

void zx_key(uint8_t key, bool down) {
    if (key == ZXK_NONE)
        return;
    const uint8_t row = key >> 3, bit = 1u << (key & 7);
    if (down)
        zx.keyrow[row] &= (uint8_t)~bit;
    else
        zx.keyrow[row] |= bit;
}

// ---------------------------------------------------------------------------
// Ports
// ---------------------------------------------------------------------------

// What the ULA puts on the data bus while it reads the screen (games like Arkanoid and
// Cobra sync to it), 0xFF in the border and during the idle half of each 8 T group.
static uint8_t floating_bus(uint32_t t) {
    const zx_timing_t *tm = zx.tm;
    if (t < tm->first_line)
        return 0xFF;
    const uint32_t rel = t - tm->first_line;
    const uint32_t line = rel / tm->line;
    if (line >= 192)
        return 0xFF;
    const uint32_t x = rel % tm->line;
    if (x >= 128)
        return 0xFF;
    const uint32_t phase = x & 7, col = (x >> 3) * 2;
    const uint8_t *scr = zx_screen();
    const uint32_t bm = ((line & 0xC0) << 5) | ((line & 0x07) << 8) | ((line & 0x38) << 2);
    const uint32_t at = 0x1800 + (line >> 3) * 32;
    switch (phase) {
    case 0: return scr[bm + col];
    case 1: return scr[at + col];
    case 2: return scr[bm + col + 1];
    case 3: return scr[at + col + 1];
    default: return 0xFF;
    }
}

uint8_t zx_port_in(unsigned port, int t) {
    const uint32_t now = zx.t0 + (uint32_t)t;

    if (!(port & 1)) {
        uint8_t v = 0x1F;
        const uint8_t hi = (uint8_t)(port >> 8);
        for (int r = 0; r < 8; r++)
            if (!(hi & (1u << r)))
                v &= zx.keyrow[r];
        zx.fe_reads++;
        bool ear;
        if (tape_playing())
            ear = tape_ear(now);
        else
            ear = (zx.ula_out & 0x10) != 0; // issue 3: EAR follows the speaker bit
        return (uint8_t)(0xA0 | v | (ear ? 0x40 : 0));
    }

    if (zx.mouse_on) {
        switch (port) {
        case 0xFBDF: return zx.mouse_x;
        case 0xFFDF: return zx.mouse_y;
        case 0xFADF: return zx.mouse_buttons;
        default: break;
        }
    }

    if (zx.kempston_on && (port & 0xE0) == 0)
        return zx.kempston;

    if (zx.model == ZX_128K && (port & 0xC002) == 0xC000)
        return sound_ay_read();

    return floating_bus(now);
}

int zx_port_out(unsigned port, unsigned v, int t) {
    const uint32_t now = zx.t0 + (uint32_t)t;

    if (!(port & 1)) {
        const uint8_t b = v & 7;
        if (b != zx.border) {
            zx.border = b;
            if (zx.border_n < ZX_BORDER_LOG) {
                zx.border_t[zx.border_n] = now;
                zx.border_c[zx.border_n] = b;
                zx.border_n++;
            }
        }
        if ((v ^ zx.ula_out) & 0x18)
            sound_beeper(now, (uint8_t)v);
        zx.ula_out = (uint8_t)v;
    }

    if (zx.model == ZX_128K) {
        if (!(port & 0x8002)) {
            if (!zx.paging_locked)
                zx_set_7ffd((uint8_t)v);
        } else if ((port & 0xC002) == 0xC000) {
            sound_ay_select((uint8_t)v);
        } else if ((port & 0xC002) == 0x8000) {
            sound_ay_write(now, (uint8_t)v);
        }
    }
    return 0;
}

int zx_trap_armed(void) {
    return zx_rom48_paged() && tape_trap_wanted();
}

// ---------------------------------------------------------------------------
// Frame
// ---------------------------------------------------------------------------

void zx_run_frame(void) {
    const uint32_t len = zx.tm->frame;
    int32_t t = zx.frame_t;

    zx.border_at_start = zx.border;
    zx.border_n = 0;
    zx.fe_reads = 0;

    // The ULA holds /INT low for 32 T-states at the start of the frame.
    if (zx.cpu.iff1 && t < 32) {
        zx.t0 = (uint32_t)t;
        t += Z80Interrupt(&zx.cpu, 0xFF, 0);
    }

    while ((uint32_t)t < len) {
        zx.t0 = (uint32_t)t;
        t += Z80Emulate(&zx.cpu, (int)(len - (uint32_t)t), 0);
        if (zx.cpu.status == Z80_STATUS_TRAP) {
            zx.cpu.status = 0;
            tape_trap_ld_bytes(&zx.cpu);
            t += 100; // a token cost; the real load took seconds
        } else if (zx.cpu.status == 0 && (uint32_t)t < len && zx.cpu.iff1 && t < 32) {
            // EI right at the frame start: the INT is still pending
            zx.t0 = (uint32_t)t;
            t += Z80Interrupt(&zx.cpu, 0xFF, 0);
        }
    }

    sound_frame_end(len);
    tape_frame_end(len);
    zx.frame_t = t - (int32_t)len;
    zx.frame_count++;
}
