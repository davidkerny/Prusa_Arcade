/*
 * Linker script for prusa_carma on Prusa xBuddy / XLBuddy (STM32F427ZI) behind the Prusa
 * bootloader (prusa_duke3d's without its data header; this game's memory split: the render
 * demo's colour buffer and log in CCM via section .ccm, the stack above them).
 *
 * Layout taken from Prusa-Firmware-Buddy src/device/stm32f4/linker/stm32f42x_boot.ld
 * and stm32f4_platform.ld:
 *   0x08000000-0x0801FFFF  Prusa bootloader       -- never touched
 *   0x08020000-0x080201FF  firmware descriptor    -- written by the bootloader from the .bbf
 *   0x08020200-...         this firmware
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
/* BRender's stack use is measured on the printer (painted, port/xb_demo.c shows it and stops
   with an error before it reaches the CCM variables). */
_min_stack = 16K;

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

    /* malloc() heap: everything left in main SRAM (BRender's allocations, port/mem_track.c). */
    _heap_start = _ebss;
    _heap_end = ORIGIN(RAM) + LENGTH(RAM);


    __flash_used = LOADADDR(.data) + SIZEOF(.data);
    __flash_end = ORIGIN(FLASH) + LENGTH(FLASH);

}
