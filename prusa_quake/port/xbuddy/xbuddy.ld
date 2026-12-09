/*
 * Linker script for prusa_quake on the xBuddy / XLBuddy (STM32F427ZI) behind the Prusa bootloader.
 *
 *   0x08000000-0x0801FFFF  Prusa bootloader       -- never touched
 *   0x08020000-0x080201FF  firmware descriptor    -- written by the bootloader from the .bbf
 *   0x08020200-CACHE       this firmware (FLASH below)
 *   CACHE-0x081FFFFF       flash cache for the game data (port/pcache.c, xb_main.c): the only
 *                          flash this firmware erases/programs; CACHE = sector 10, 0x080C0000
 *   0x20000000-0x200000FF  DXRAM shared with the bootloader -- kept out of our RAM region
 *
 * SRAM (DMA-capable): z-buffer + status bar rows (d_zbuffer), the 3D view (displayBuffer), the
 * display line buffers, USB/FatFs buffers, everything else by default.
 * CCM (CPU only): the engine's zone (staticZone, edicts, entities ...) and the stack.
 */
ENTRY(Reset_Handler)

MEMORY
{
    FLASH (rx)  : ORIGIN = 0x08020200, LENGTH = QUAKE_CACHE_START - 0x08020200
    RAM   (rwx) : ORIGIN = 0x20000100, LENGTH = 192K - 0x100
    CCM   (rw)  : ORIGIN = 0x10000000, LENGTH = 64K
}

_estack = ORIGIN(CCM) + LENGTH(CCM);   /* stack: top of CCM, below it only the zone */

SECTIONS
{
    .isr_vector : { KEEP(*(.isr_vector)) } > FLASH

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
        *(.ramfunc .ramfunc.*)
        *(.data .data.*)
        . = ALIGN(4);
        _edata = .;
    } > RAM AT > FLASH
    __flash_used_end = LOADADDR(.data) + SIZEOF(.data);
    __cache_start = QUAKE_CACHE_START;   /* sector 10 (-xflash: 11): the flash cache (port/xbuddy/flash_cache.c), Makefile --defsym */
    ASSERT(__flash_used_end <= __cache_start, "firmware image reaches into the flash cache region")

    /* Breadcrumb of the last boot (xb_main.c): never cleared at reset. */
    .noinit (NOLOAD) :
    {
        KEEP(*(.noinit .noinit.*))
        . = ALIGN(8);
    } > CCM

    /* CCM: CPU-only memory (no DMA). */
    .ccm (NOLOAD) :
    {
        . = ALIGN(8);
        _sccm = .;
        *(.ccm .ccm.*)
        *(.bss.staticZone)
        *(.bss.ranges)   /* port/pcache.c, CPU only */
        . = ALIGN(32);
        _eccm = .;
        _sguard = .;   /* 32 bytes, no access (MPU): a stack overflow faults here */
        . = . + 32;
        _sstack = .;   /* the stack grows down to here */
    } > CCM


    .bss (NOLOAD) :
    {
        . = ALIGN(4);
        _sbss = .;
        *(.bss .bss.*)
        *(COMMON)
        . = ALIGN(8);
        _ebss = .;
    } > RAM

    _heap_start = _ebss;
    _heap_end = _ebss;                 /* no malloc heap: the engine has its zone */
    _stack_size = _estack - _sstack;
    ASSERT(_stack_size >= 24K, "CCM: less than 24 KB left for the stack (render path needs ~24 KB)")
}
