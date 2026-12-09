/*
 * Linker script for Duke Nukem 3D on Prusa xBuddy / XLBuddy (STM32F427ZI) behind the Prusa
 * bootloader (prusa_doomed's, with the data header and the memory split of this game).
 *
 * Layout taken from Prusa-Firmware-Buddy src/device/stm32f4/linker/stm32f42x_boot.ld
 * and stm32f4_platform.ld:
 *   0x08000000-0x0801FFFF  Prusa bootloader       -- never touched
 *   0x08020000-0x080201FF  firmware descriptor    -- written by the bootloader from the .bbf
 *   0x08020200-...         this firmware, then the data pack (tools/attach_data.py) at duke_data
 *   0x20000000-0x20000063  DXRAM shared with the bootloader -- kept out of our RAM region
 *   0x40024000             backup SRAM (power panic data) -- not mapped, never touched
 */

ENTRY(Reset_Handler)

MEMORY
{
    FLASH (rx)  : ORIGIN = 0x08020200, LENGTH = 1919K
    RAM   (rwx) : ORIGIN = 0x20000100, LENGTH = 192K - 0x100
    CCM   (rw)  : ORIGIN = 0x10000000, LENGTH = 64K
}

_estack = ORIGIN(CCM) + LENGTH(CCM);   /* main stack at the top of CCM */
/* The engine keeps big buffers on the stack (displayrooms 22 KB, flats 8 KB): tools/cachegen
   measured 38 KB (see DETAILS.md); port/xb_main.c stops with an error if it ever comes near. */
_min_stack = 40K;

SECTIONS
{
    .isr_vector :
    {
        KEEP(*(.isr_vector))
    } > FLASH

    .text :
    {
        . = ALIGN(4);
        *(.text .text.*)
        *(.rodata .rodata.*)
        *(.glue_7) *(.glue_7t) *(.eh_frame)
        KEEP(*(.init)) KEEP(*(.fini))
        . = ALIGN(4);
    } > FLASH

    .ARM.extab : { *(.ARM.extab* .gnu.linkonce.armextab.*) } > FLASH
    .ARM.exidx : { __exidx_start = .; *(.ARM.exidx*) __exidx_end = .; } > FLASH

    .preinit_array : { PROVIDE_HIDDEN(__preinit_array_start = .); KEEP(*(.preinit_array*)) PROVIDE_HIDDEN(__preinit_array_end = .); } > FLASH
    .init_array    : { PROVIDE_HIDDEN(__init_array_start = .); KEEP(*(SORT(.init_array.*))) KEEP(*(.init_array*)) PROVIDE_HIDDEN(__init_array_end = .); } > FLASH
    .fini_array    : { PROVIDE_HIDDEN(__fini_array_start = .); KEEP(*(SORT(.fini_array.*))) KEEP(*(.fini_array*)) PROVIDE_HIDDEN(__fini_array_end = .); } > FLASH

    /* Game data header, before .data so it stays in the code's load segment (qemu-arm loads this
       ELF for tools/cachegen). tools/attach_data.py finds it by its magic, fills in version and
       length and appends the data pack at duke_data, the first 32-byte boundary after the image. */
    .gamedata : ALIGN(32)
    {
        duke_data_header = ABSOLUTE(.);
        LONG(0x454B5544) LONG(0x442D4433) LONG(0x2D415441) LONG(0x21524448) /* "DUKE3D-DATA-HDR!" */
        LONG(0) /* version */
        LONG(0) /* length */
        LONG(0)
        LONG(0)
    } > FLASH

    _sidata = LOADADDR(.data);
    .data :
    {
        . = ALIGN(4);
        _sdata = .;
        *(.data .data.*)
        . = ALIGN(4);
        _edata = .;
    } > RAM AT > FLASH

    /* CCM: CPU-only memory (no DMA): the stack and a few CPU-only buffers below it. */
    .ccm (NOLOAD) :
    {
        . = ALIGN(4);
        _sccm = .;
        *(.ccm .ccm.*)
        /* the engine's biggest CPU-only array (-fdata-sections names it) */
        *(.bss.ramHittype)
        . = ALIGN(4);
        _eccm = .;
    } > CCM
    /* before .bss: the first matching rule takes an input section */
    ASSERT(_eccm + _min_stack <= _estack, "CCM overflow: less than _min_stack left for the stack")

    .bss (NOLOAD) :
    {
        . = ALIGN(4);
        _sbss = .;
        *(.bss .bss.*)
        *(COMMON)
        . = ALIGN(8);
        _ebss = .;
    } > RAM

    /* malloc() heap: everything left in main SRAM (the zone allocator takes most of it). */
    _heap_start = _ebss;
    _heap_end = ORIGIN(RAM) + LENGTH(RAM);


    __flash_used = LOADADDR(.data) + SIZEOF(.data);
    duke_data = ALIGN(__flash_used, 32);
    __flash_end = ORIGIN(FLASH) + LENGTH(FLASH);

}
