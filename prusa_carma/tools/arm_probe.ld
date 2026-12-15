/*
 * ARM probe only (make arm-probe): oversized regions so that the link always succeeds and
 * tools/static_ram.py can report how far over the printer's limits the engine is.
 * The real memory map (behind the Prusa bootloader) is in prusa_duke3d/platform/xbuddy/xbuddy.ld:
 * flash 0x08020200 + 1919 KB, SRAM 0x20000100 + 192 KB - 256 B, CCM 0x10000000 + 64 KB.
 */
ENTRY(main)

MEMORY
{
    FLASH (rx)  : ORIGIN = 0x08020200, LENGTH = 16M
    RAM   (rwx) : ORIGIN = 0x20000100, LENGTH = 16M
}

SECTIONS
{
    .text : { *(.text .text.*) *(.glue_7) *(.glue_7t) KEEP(*(.init)) KEEP(*(.fini)) } > FLASH
    .rodata : { *(.rodata .rodata.*) } > FLASH
    .ARM.extab : { *(.ARM.extab* .gnu.linkonce.armextab.*) } > FLASH
    .ARM.exidx : { __exidx_start = .; *(.ARM.exidx*) __exidx_end = .; } > FLASH
    .init_array : { KEEP(*(SORT(.init_array.*))) KEEP(*(.init_array*)) } > FLASH
    .fini_array : { KEEP(*(SORT(.fini_array.*))) KEEP(*(.fini_array*)) } > FLASH
    .data : { *(.data .data.*) } > RAM AT > FLASH
    .bss (NOLOAD) : { *(.bss .bss.*) *(COMMON) } > RAM
    __heap_start = .;
    __heap_end = ORIGIN(RAM) + LENGTH(RAM);
}
