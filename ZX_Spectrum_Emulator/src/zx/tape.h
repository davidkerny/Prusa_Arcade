// Tape deck: TAP and TZX images played as a real EAR signal, plus an instant ROM trap
// for standard-speed blocks (LD-BYTES at 0x0556).
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "z80emu.h"

bool tape_insert(const char *path); // TAP or TZX, from the drive
void tape_eject(void);
bool tape_inserted(void);
void tape_rewind(void);

// Playing = the EAR input follows the tape. The deck pauses itself when no loader
// reads the EAR and starts again when one does (multi-load games).
bool tape_playing(void);
bool tape_ear(uint32_t t);          // EAR level at frame T-state t
bool tape_loader_active(void);      // a loader polls the EAR right now (fast-forward hint)
bool tape_trap_wanted(void);        // next block can be loaded by the ROM trap
void tape_trap_ld_bytes(Z80_STATE *cpu);
void tape_frame_end(uint32_t frame_len);

bool tape_instant(void);            // ROM trap enabled (default)
void tape_set_instant(bool on);

uint8_t tape_percent(void);         // position for the status line
bool tape_at_end(void);
