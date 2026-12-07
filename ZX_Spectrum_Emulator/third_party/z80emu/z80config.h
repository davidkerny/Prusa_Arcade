/* z80config.h - zx-mk4 configuration of z80emu. */
#ifndef __Z80CONFIG_INCLUDED__
#define __Z80CONFIG_INCLUDED__

/* Little endian (Cortex-M4 and x86). */
#define Z80_LITTLE_ENDIAN

/* Not needed: z80emu keeps the CPU running and we only stop it on our own traps. */
/* #define Z80_CATCH_HALT */

#endif
