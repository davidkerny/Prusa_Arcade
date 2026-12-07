/* zx_bus.h - what z80user.h needs from the Spectrum (implemented in src/zx/zx.c). */
#ifndef ZX_BUS_H
#define ZX_BUS_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* The four 16 KB pages the CPU sees; page 0 is ROM (writes are dropped). */
extern uint8_t *zx_page[4];

/* Address of the ROM routine the tape trap stops at (0x0556 = LD-BYTES). */
extern unsigned zx_trap_pc;
int zx_trap_armed(void);

/* t = T-states since the start of the current Z80Emulate() call. */
uint8_t zx_port_in(unsigned port, int t);
/* Non-zero return stops Z80Emulate() after this instruction. */
int zx_port_out(unsigned port, unsigned value, int t);

#ifdef __cplusplus
}
#endif

#endif
