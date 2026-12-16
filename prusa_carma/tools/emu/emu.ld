/*
 * The game on an emulated Cortex-M4F (make emu, tools/emu/run.py): the printer's flash address,
 * but a RAM far bigger than the printer's (loading a race needs megabytes); newlib with ARM
 * semihosting (librdimon) for files and the console. Not a firmware: the runner loads every
 * segment at its run address (no .data copy), rdimon's crt0 zeroes .bss, asks the runner for
 * the heap and stack (SYS_HEAPINFO) and the command line, calls main().
 */
ENTRY(_start)

MEMORY
{
    FLASH (rx)      : ORIGIN = 0x08020200, LENGTH = 3M
    LOADER (rx)     : ORIGIN = 0x08B00000, LENGTH = 1M
    FLASHDATA (rw)  : ORIGIN = 0x08C00000, LENGTH = 4M
    RAM   (rwx)     : ORIGIN = 0x20000000, LENGTH = 64M
}

SECTIONS
{
    /* the image's code: racecode.ld (tools/emu/racecode.py: the functions a race enters and the
     * C library; without a list all code); the rest goes to .loadertext below */
    .text : {
        KEEP(*(.init)) KEEP(*(.fini))
        INCLUDE racecode.ld
        *(.glue_7) *(.glue_7t) *(.eh_frame)
    } > FLASH
    .rodata : { *(.rodata .rodata.*) } > FLASH
    /* code only loading needs: in the snapshot builder's emulator, not in the printer's image */
    .loadertext : { __loadertext_start__ = .; *(.text .text.*) __loadertext_end__ = .; } > LOADER
    .ARM.extab : { *(.ARM.extab* .gnu.linkonce.armextab.*) } > FLASH
    .ARM.exidx : { __exidx_start = .; *(.ARM.exidx*) __exidx_end = .; } > FLASH
    .preinit_array : {
        PROVIDE_HIDDEN(__preinit_array_start = .); KEEP(*(.preinit_array*)) PROVIDE_HIDDEN(__preinit_array_end = .);
    } > FLASH
    .init_array : {
        PROVIDE_HIDDEN(__init_array_start = .); KEEP(*(SORT(.init_array.*))) KEEP(*(.init_array*))
        PROVIDE_HIDDEN(__init_array_end = .);
    } > FLASH
    .fini_array : {
        PROVIDE_HIDDEN(__fini_array_start = .); KEEP(*(SORT(.fini_array.*))) KEEP(*(.fini_array*))
        PROVIDE_HIDDEN(__fini_array_end = .);
    } > FLASH
    /* static variables a race never writes (flashdata.ld: tools/emu/flashdata.py; empty: none):
     * written while loading in the snapshot builder, flash on the printer (HANDOFF.md, phase C) */
    .flashdata : { __flashdata_start__ = .; INCLUDE flashdata.ld __flashdata_end__ = .; } > FLASHDATA
    .data : { __data_start__ = .; *(.data .data.*) __data_end__ = .; } > RAM AT > FLASH
    .bss (NOLOAD) : { __bss_start__ = .; *(.bss .bss.*) *(COMMON) __bss_end__ = .; } > RAM
    end = .;
    __end__ = .;
    __stack = ORIGIN(RAM) + LENGTH(RAM);
}
