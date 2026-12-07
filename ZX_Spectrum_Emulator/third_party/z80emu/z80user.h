/* z80user.h - memory and I/O glue between z80emu and the Spectrum (src/zx/zx.c).
 * The Spectrum memory map is four 16 KB pages; page 0 is ROM and never written. */
#ifndef __Z80USER_INCLUDED__
#define __Z80USER_INCLUDED__

#include "zx_bus.h"

#define Z80_READ_BYTE(address, x)                                         \
{                                                                         \
        unsigned _a = (unsigned)(address) & 0xffffu;                      \
        (x) = zx_page[_a >> 14][_a & 0x3fffu];                            \
}

#define Z80_FETCH_BYTE(address, x)              Z80_READ_BYTE((address), (x))

#define Z80_READ_WORD(address, x)                                         \
{                                                                         \
        unsigned _a = (unsigned)(address) & 0xffffu;                      \
        unsigned _b = (_a + 1) & 0xffffu;                                 \
        (x) = zx_page[_a >> 14][_a & 0x3fffu]                             \
            | (zx_page[_b >> 14][_b & 0x3fffu] << 8);                     \
}

#define Z80_FETCH_WORD(address, x)              Z80_READ_WORD((address), (x))

#define Z80_WRITE_BYTE(address, x)                                        \
{                                                                         \
        unsigned _a = (unsigned)(address) & 0xffffu;                      \
        if (_a >= 0x4000u)                                                \
                zx_page[_a >> 14][_a & 0x3fffu] = (unsigned char)(x);     \
}

#define Z80_WRITE_WORD(address, x)                                        \
{                                                                         \
        unsigned _a = (unsigned)(address) & 0xffffu;                      \
        unsigned _b = (_a + 1) & 0xffffu;                                 \
        if (_a >= 0x4000u)                                                \
                zx_page[_a >> 14][_a & 0x3fffu] = (unsigned char)(x);     \
        if (_b >= 0x4000u)                                                \
                zx_page[_b >> 14][_b & 0x3fffu] = (unsigned char)((x) >> 8); \
}

#define Z80_READ_WORD_INTERRUPT(address, x)     Z80_READ_WORD((address), (x))
#define Z80_WRITE_WORD_INTERRUPT(address, x)    Z80_WRITE_WORD((address), (x))

/* elapsed_cycles is z80emu's T-state counter inside the current Z80Emulate() call. */
#define Z80_INPUT_BYTE(port, x)                                           \
{                                                                         \
        (x) = zx_port_in((unsigned)(port) & 0xffffu, elapsed_cycles);     \
}

#define Z80_OUTPUT_BYTE(port, x)                                          \
{                                                                         \
        if (zx_port_out((unsigned)(port) & 0xffffu, (x) & 0xff, elapsed_cycles)) \
                number_cycles = 0;                                        \
}

/* Stop before the ROM's LD-BYTES when the tape trap is armed (src/zx/tape.c). */
#define Z80_TRAP_CHECK(pc)                                                \
{                                                                         \
        if (((pc) & 0xffff) == zx_trap_pc && zx_trap_armed()) {           \
                state->status = Z80_STATUS_TRAP;                          \
                goto stop_emulation;                                      \
        }                                                                 \
}

#endif
