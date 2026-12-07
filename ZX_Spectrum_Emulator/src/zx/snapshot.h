// Snapshots: .Z80 (versions 1-3, 48K and 128K) and .SNA (48K and 128K).
#pragma once

#include <stdbool.h>

#include "zx.h"

// Which machine the snapshot needs (read from its header).
bool snap_probe(const char *path, zx_model_t *model);
// Load into the machine, which the caller has already reset to the probed model.
bool snap_load(const char *path);
// Save the running machine as .SNA (48K or 128K format).
bool snap_save_sna(const char *path);
