/*
 * The game's printer image (port/xb_plat.h): one ELF whose addresses are the printer's, run by
 * the snapshot builder (tools/emu/run.py) and, made into an image from its snapshot
 * (tools/printer/build_image.py), by the printer.
 *
 * The printer's memory (as platform/xbuddy/xbuddy.ld):
 *   FLASH 0x08020200 1919K  vectors, board code, the race's code and the library it reaches,
 *                           constants, the static variables a race never writes (.flashdata),
 *                           the race's flash data (the arena), then the packed RAM image
 *   SRAM  0x20000100 192K-256  the board's variables (not part of the snapshot), the game's,
 *                           the 192x120 colour window (the display's DMA reads it), the heap;
 *                           the startup's stack at its end until the race's stack is back
 *   CCM   0x10000000 64K    the 192x120 depth window, the game's stack (no DMA here)
 * and what only the builder's emulator has:
 *   LOADER 0x08B00000       the loaders' code, the builder's platform (PC test layer), their
 *                           constants
 *   LOADERDATA 0x33000000   variables and constants of the game that no race reaches
 *   EMUDATA 0x34000000      the builder's variables, newlib's malloc heap
 * (the arena of blocks freed while loading is 0x30000000, port/xb_heap.c).
 *
 * The first matching rule takes an input section: the emulator-only sections come first.
 */
ENTRY(carma_builder_start)
EXTERN(xb_fault xgio_dma_irq) /* tools/printer/build_image.py points vectors at them */
EXTERN(carma_test_layout) /* port/host_probe.c: tools/printer/boot_test.py reads it */

MEMORY
{
    FLASH   (rx)  : ORIGIN = 0x08020200, LENGTH = 1919K
    SRAM    (rwx) : ORIGIN = 0x20000100, LENGTH = 192K - 0x100
    CCM     (rw)  : ORIGIN = 0x10000000, LENGTH = 64K
    LOADER  (rx)  : ORIGIN = 0x08B00000, LENGTH = 4M
    LOADERDATA (rw) : ORIGIN = 0x33000000, LENGTH = 15M
    EMUDATA (rw)  : ORIGIN = 0x34000000, LENGTH = 64M
}

/* the printer's startup runs here until xb_boot.c switches to the game's stack */
_estack = ORIGIN(SRAM) + LENGTH(SRAM);
/* the game's stack: the top of CCM, above the depth window */
__stack_top = ORIGIN(CCM) + LENGTH(CCM);
/* code addresses outside the image (port/xb_log.c missing_function()) */
__loader_start = ORIGIN(LOADER);
__loader_end = ORIGIN(LOADER) + LENGTH(LOADER);

SECTIONS
{
    /* ---- the emulator only ---- */
    .emu_text : {
        *port/host_*.o(.text .text.* .rodata .rodata.*)
        *port/plat_host.o(.text .text.* .rodata .rodata.*)
        *port/os_host.o(.text .text.* .rodata .rodata.*)
        *port/func_trace.o(.text .text.* .rodata .rodata.*)
        *port/script.o(.text .text.* .rodata .rodata.*)
        *port/emu_posix.o(.text .text.* .rodata .rodata.*)
    } > LOADER
    .emu_data : {
        *(.emu_data)
        *port/host_*.o(.data .data.* .bss .bss.* COMMON)
        *port/plat_host.o(.data .data.* .bss .bss.* COMMON)
        *port/os_host.o(.data .data.* .bss .bss.* COMMON)
        *port/func_trace.o(.data .data.* .bss .bss.* COMMON)
        *port/script.o(.data .data.* .bss .bss.* COMMON)
        *port/emu_posix.o(.data .data.* .bss .bss.* COMMON)
        INCLUDE emudata.ld
        . = ALIGN(8);
        __emu_heap_start = .;
    } > EMUDATA
    __emu_heap_end = ORIGIN(EMUDATA) + LENGTH(EMUDATA);
    /* the variables, constants and strings only loading and the menus use, as emudata.ld has those
     * only the builder's platform uses (tools/emu/unused.py): the end of the arena of temporary
     * blocks, inaccessible once a race is restored (run.py --protect) */
    .loaderdata : { . = ALIGN(8); INCLUDE loaderdata.ld . = ALIGN(8); } > LOADERDATA

    /* ---- the printer's flash ---- */
    .isr_vector : { KEEP(*(.isr_vector)) } > FLASH
    .text : {
        . = ALIGN(4);
        *platform/xbuddy/*.o(.text .text.*)
        *port/xb_*.o(.text .text.*)
        INCLUDE racecode.ld
        *(.glue_7) *(.glue_7t) *(.eh_frame)
        . = ALIGN(4);
    } > FLASH
    .rodata : { *(.rodata .rodata.*) } > FLASH
    /* the C library's rest is the builder platform's as well, which plays a restored race in the
     * emulator; that no race code reaches it is tools/emu/libreach.py's check */
    .emu_libtext : { *lib?.a:*(.text .text.*) *libgcc.a:*(.text .text.*) } > LOADER
    /* pages of its own: run.py --protect makes them inaccessible after a restore */
    .loadertext : { . = ALIGN(4096); __loadertext_start__ = .; *(.text .text.*) . = ALIGN(4096); __loadertext_end__ = .; } > LOADER
    .ARM.extab : { *(.ARM.extab* .gnu.linkonce.armextab.*) } > FLASH
    .ARM.exidx : { __exidx_start = .; *(.ARM.exidx*) __exidx_end = .; } > FLASH
    .preinit_array : { PROVIDE_HIDDEN(__preinit_array_start = .); KEEP(*(.preinit_array*)) PROVIDE_HIDDEN(__preinit_array_end = .); } > FLASH
    .init_array    : { PROVIDE_HIDDEN(__init_array_start = .); KEEP(*(SORT(.init_array.*))) KEEP(*(.init_array*)) PROVIDE_HIDDEN(__init_array_end = .); } > FLASH
    .fini_array    : { PROVIDE_HIDDEN(__fini_array_start = .); KEEP(*(SORT(.fini_array.*))) KEEP(*(.fini_array*)) PROVIDE_HIDDEN(__fini_array_end = .); } > FLASH

    /* the board's variables: set up by the printer's startup (board.c copies and clears them),
     * never by the snapshot */
    .board_data : {
        . = ALIGN(4);
        _sdata = .;
        *platform/xbuddy/*.o(.data .data.*)
        *port/xb_boot.o(.data .data.*)
        *port/xb_log.o(.data .data.*)
        *port/xb_game.o(.data .data.*)
        *port/xb_game_io.o(.data .data.*)
        . = ALIGN(4);
        _edata = .;
    } > SRAM AT > FLASH
    _sidata = LOADADDR(.board_data);
    .board_bss (NOLOAD) : {
        . = ALIGN(8);
        _sbss = .;
        *platform/xbuddy/*.o(.bss .bss.* COMMON)
        *port/xb_boot.o(.bss .bss.* COMMON)
        *port/xb_log.o(.bss .bss.* COMMON)
        *port/xb_game.o(.bss .bss.* COMMON)
        *port/xb_game_io.o(.bss .bss.* COMMON)
        . = ALIGN(8);
        _ebss = .;
    } > SRAM

    /* the static variables a race never writes (flashdata.ld: tools/emu/flashdata.py): the
     * builder writes them while loading, the image holds their values */
    .flashdata : {
        . = ALIGN(8);
        __flashdata_start__ = .;
        INCLUDE flashdata.ld
        . = ALIGN(8);
        __flashdata_end__ = .;
    } > FLASH
    /* the race's flash data from here on (port/xb_heap.c); the builder lets it run past the
     * printer's flash, and tools/printer/build_image.py says by how much */
    __fd_arena_start = .;
    __fd_arena_limit = 0x08A00000;

    /* ---- the game's RAM: the snapshot ---- */
    .data : {
        . = ALIGN(8);
        __game_ram_start__ = .;
        *(.data .data.*)
        . = ALIGN(8);
    } > SRAM AT > LOADER
    .bss (NOLOAD) : {
        . = ALIGN(8);
        *(.bss .bss.*)
        *(COMMON)
        . = ALIGN(8);
        __game_ram_end__ = .;
    } > SRAM
    __bss_start__ = ADDR(.bss);
    __bss_end__ = __game_ram_end__;
    .window_colour (NOLOAD) : { . = ALIGN(8); *(.window_colour) . = ALIGN(8); } > SRAM
    __heap_start = .;
    /* the split ELF, which only the emulator runs, still has the variables no race reaches: more RAM
     * than the chip's for it (Makefile), 0 for the printer's */
    PROVIDE(__spare_ram = 0);
    __heap_end = ORIGIN(SRAM) + LENGTH(SRAM) + __spare_ram;

    .window_depth (NOLOAD) : { . = ALIGN(8); *(.window_depth) . = ALIGN(8); } > CCM
    .ccm (NOLOAD) : { . = ALIGN(8); _sccm = .; *(.ccm .ccm.*) . = ALIGN(8); _eccm = .; } > CCM
    ASSERT(_eccm + 12K <= __stack_top, "CCM: less than 12 KB left for the game's stack")

    __flash_used = LOADADDR(.board_data) + SIZEOF(.board_data);
    __flash_end = ORIGIN(FLASH) + LENGTH(FLASH);
    end = __emu_heap_start;
}
