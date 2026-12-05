/* The processed WAD for the host test, laid out like tools/attach_wad.py puts it in
   flash: a 32 byte doom_iwad_header_t, then the WAD, 32-byte aligned. */
    .section .rodata.doom_iwad,"a"
    .balign 32
    .globl doom_iwad_header
doom_iwad_header:
    .ascii "GBADOOM-IWAD-HDR"
    .long 15                            /* DOOM_IWAD_VERSION */
    .long doom_iwad_end - doom_iwad     /* length */
    .long 0, 0
    .balign 32
    .globl doom_iwad
doom_iwad:
    .incbin WAD_FILE
doom_iwad_end:
    .section .note.GNU-stack,"",@progbits
