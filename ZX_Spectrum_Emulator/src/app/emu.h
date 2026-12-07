// Machine control shared by the printer and the PC test build: memory, ROMs, starting
// games, typed key sequences.
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "zx.h"

typedef enum { MODEL_AUTO = 0, MODEL_48 = 1, MODEL_128 = 2 } model_pref_t;

// Where things live on the drive.
#define ZX_DIR       "/ZX"
#define ZX_ROM_DIR   "/ZX/ROM"
#define ZX_SAVE_DIR  "/ZX/SAVES"

void emu_init(uint8_t *rom_mem, uint8_t *const banks[8]);

// Load the ROM of a model from the drive and reset. false: ROM file missing (see emu_error).
bool emu_power_on(zx_model_t model);
// Start a .tap/.tzx (types LOAD "" for you), .z80 or .sna.
bool emu_launch(const char *path, model_pref_t pref);
const char *emu_error(void);
const char *emu_game_path(void); // last launched game ("" = none)
const char *emu_game_name(void); // file name without folder

bool emu_is_game_file(const char *name);

// One emulated frame. Returns true when the frame should not be shown or paced
// (start-up and tape fast-forward).
bool emu_frame(void);

// Keys typed by the machine itself (LOAD ""), merged into the matrix every frame.
void emu_apply_typed_keys(void);
bool emu_typing(void);

// Quick save / load of the running game (ZX/SAVES/<game>.sna).
bool emu_quick_save(void);
bool emu_quick_load(void);
bool emu_quick_exists(void);
