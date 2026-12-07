/*
 * Linker script for the ZX Spectrum emulator (from Doom for MK4) on Prusa xBuddy (STM32F427ZI) behind the Prusa bootloader.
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
_min_stack = 12K;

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

    .bss (NOLOAD) :
    {
        . = ALIGN(4);
        _sbss = .;
        *(.bss .bss.*)
        *(COMMON)
        . = ALIGN(8);
        _ebss = .;
    } > RAM

    /* malloc() heap: whatever is left in main SRAM (the emulator itself does not use malloc). */
    _heap_start = _ebss;
    _heap_end = ORIGIN(RAM) + LENGTH(RAM);

    /* CCM: CPU-only memory (no DMA): three of the Spectrum's RAM banks, then the stack. */
    .ccm (NOLOAD) :
    {
        . = ALIGN(4);
        _sccm = .;
        *(.ccm .ccm.*)
        . = ALIGN(4);
        _eccm = .;
    } > CCM
    ASSERT(_eccm + _min_stack <= _estack, "CCM overflow: less than 12 KB left for the stack")

    __flash_used = LOADADDR(.data) + SIZEOF(.data);
    __flash_end = ORIGIN(FLASH) + LENGTH(FLASH);

}
