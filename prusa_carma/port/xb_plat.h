/*
 * The game's printer image (make printer, tools/printer/): one ELF, two lives.
 *
 * - The builder: tools/emu/run.py runs it on an emulated Cortex-M4 with carma_builder_flag set to
 *   1 (port/xb_boot.c). The PC test's platform layer (plat_host.c, host_main.c, script.c, ...,
 *   compiled with CARMA_BUILDER_PLAT and linked into regions only the emulator has) loads the
 *   game and a race through ARM semihosting; at carma_snapshot_point() (xb_heap.c) the emulator
 *   saves the memory, and tools/printer/build_image.py makes the firmware of it: the flash parts,
 *   the flash data the race reads (textures, models, ...) and the game's RAM, compressed.
 * - The printer: the bootloader starts it at Reset_Handler (platform/xbuddy/board.c, with the
 *   board's own static memory and a stack above the heap); main() (xb_boot.c) unpacks the game's
 *   RAM, points the game at the printer's platform (xb_game.c) and goes on inside
 *   carma_snapshot_point(), as if nothing had happened since.
 *
 * Both lives share every address of the game's code and data: that is why it is one ELF.
 */
#ifndef XB_PLAT_H
#define XB_PLAT_H

#include "carma_port.h"

#include <stdint.h>

/* Data only the builder uses, in the emulator's own memory (tools/printer/printer.ld): not a byte
 * of the printer's RAM; code reading it must check carma_builder_flag first */
#define CARMA_EMU_DATA __attribute__((section(".emu_data")))

/* 0 in the image; tools/emu/run.py patches its emulated flash to 1 (volatile: the compiler must
 * read it) */
extern const volatile uint32_t carma_builder_flag;

/* The platform functions the game reaches by name (port/carma_port.h), one set per life. */
typedef struct carma_plat_t {
    void (*race_starting)(void);
    void (*hud_frame)(const carma_hud_t* hud);
    void (*hud_message)(const char* text, int lifetime_ms);
    void (*race_over)(int reason);
    unsigned (*seed)(void);
    void (*screen_wait)(void);
} carma_plat_t;

extern const carma_plat_t* carma_plat;         /* xb_dispatch.c, in the game's RAM */
extern const carma_plat_t carma_builder_plat;  /* plat_host.c (CARMA_BUILDER_PLAT) */
extern const carma_plat_t carma_printer_plat;  /* xb_game.c */

/* The snapshot is taken at the entry of this function (xb_heap.c), called right after the race
 * heap starts and before the platform hears that the race starts. */
void carma_snapshot_point(void);
/* xb_heap.c: from now on the race's own allocations (first fit above the race's blocks). */
void carma_heap_race_start(void);
uint32_t carma_heap_race_used(void);
/* The game's clock (GetTicks) at the snapshot, in ms: the printer's clock goes on from it. */
extern uint32_t carma_snapshot_ticks;

/* allsys.c: BRender's virtual frame buffer calls the harness platform's Swap and
 * PaletteChanged through its own copy of the pointers; after a change of platform */
void carma_platform_changed(void);

/* The game's key handler (the harness's SetKeyHandler), kept in the game's RAM for both lives */
extern void (*carma_key_handler)(void);

/* The builder's main (host_main.c) */
int carma_builder_main(int argc, char* argv[]);

#endif
