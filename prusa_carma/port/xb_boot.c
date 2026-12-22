/*
 * The two starts of the game's printer image (port/xb_plat.h):
 *
 * - carma_builder_start, the ELF's entry, where tools/emu/run.py begins (carma_builder_flag 1):
 *   the C library's start, the command line from semihosting, the PC test's main
 *   (host_main.c carma_builder_main). The emulator loads .data at its address and zeroes the
 *   rest, so nothing is copied here.
 * - Reset_Handler (platform/xbuddy/board.c), where the printer's bootloader begins: the board's
 *   own static memory, clocks, the safe state; then main() below: the game's RAM from the image
 *   (tools/printer/build_image.py: regions in LZ4 blocks, checked by CRC-32), the printer's
 *   platform (xb_game.c), and a jump into carma_snapshot_point() with the registers the
 *   emulator saved there. Until that jump the startup runs on a stack at the top of SRAM (the
 *   race heap's free end, _estack); the game's own stack is part of the restored RAM (CCM).
 */
#include "xb_plat.h"

#include "board.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>

const volatile uint32_t carma_builder_flag __attribute__((used)) = 0;

/* Filled in by tools/printer/build_image.py (this struct is in .rodata: the image's own copy) */
typedef struct {
    uint32_t magic;       /* "CIMG" */
    uint32_t packed;      /* address of the packed regions */
    uint32_t packed_len;
    uint32_t packed_crc;  /* CRC-32 (zlib's) of them */
    uint32_t regions;
    uint32_t core[8];     /* r4-r11 */
    uint32_t sp, lr, pc;
    uint32_t fpu[16];     /* s16-s31 */
    uint32_t fpscr;
    uint32_t image_end;   /* first byte after the image in flash */
} carma_image_hdr_t;
const volatile carma_image_hdr_t carma_image_hdr __attribute__((used)) = { 0x474d4943u, 0 };

/* A packed region: {destination, raw length, packed length} then one LZ4 block */
typedef struct {
    uint32_t dest, raw, packed; /* the block is padded to 4 bytes */
} region_hdr_t;

int xb_printf(const char* fmt, ...);
void xb_fatal(const char* what) __attribute__((noreturn));
void xb_fault(void);
/* xb_game.c: the display and the controls (xb_fatal() needs them); the game's platform */
void xb_game_board(void);
void xb_game_start(uint32_t image_end);

/* ---- the builder's start ---------------------------------------------------------------- */
extern uint32_t __stack_top[]; /* tools/printer/printer.ld: the game's stack, top of CCM */
void __libc_init_array(void);
void exit(int code) __attribute__((noreturn));

static int semihost(int op, void* arg) {
    register int r0 __asm__("r0") = op;
    register void* r1 __asm__("r1") = arg;
    __asm__ volatile("bkpt 0xab" : "+r"(r0) : "r"(r1) : "memory");
    return r0;
}

__attribute__((used, noreturn)) void carma_builder_c(void) {
    static char line[4096] CARMA_EMU_DATA;
    static char* argv[128] CARMA_EMU_DATA;
    static char out[128]; /* the board's variables (printer.ld): there on the printer, too */
    struct {
        char* text;
        int length;
    } cmd = { line, sizeof(line) - 1 };
    int argc = 0;
    char* p;

    __libc_init_array();
    /* the race prints to the same stdout on the printer (xb_log.c): no buffer of the builder's heap */
    setvbuf(stdout, out, _IOLBF, sizeof(out));
    semihost(0x15 /* SYS_GET_CMDLINE */, &cmd);
    line[sizeof(line) - 1] = '\0';
    for (p = line; /* the program's name first */ *p != '\0' && argc < 127;) {
        while (*p == ' ') {
            p++;
        }
        if (*p == '\0') {
            break;
        }
        argv[argc++] = p;
        while (*p != '\0' && *p != ' ') {
            p++;
        }
        if (*p == ' ') {
            *p++ = '\0';
        }
    }
    argv[argc] = NULL;
    exit(carma_builder_main(argc, argv));
}

__attribute__((naked, noreturn)) void carma_builder_start(void) {
    __asm volatile(
        "ldr r0, =__stack_top \n"
        "msr msp, r0          \n"
        "ldr r0, =0xE000ED88  \n" /* CPACR: the FPU on */
        "ldr r1, [r0]         \n"
        "orr r1, r1, #0xF00000\n"
        "str r1, [r0]         \n"
        "dsb                  \n"
        "isb                  \n"
        "b carma_builder_c    \n");
}

/* ---- the printer's start ---------------------------------------------------------------- */

/* LZ4 block format (frames and checksums left to the header above): raw bytes out */
static uint32_t lz4_unpack(const uint8_t* src, uint32_t len, uint8_t* dst, uint32_t cap) {
    const uint8_t* end = src + len;
    uint8_t* d = dst;
    uint8_t* dend = dst + cap;
    while (src < end) {
        uint32_t token = *src++, n = token >> 4, m, off, b;
        if (n == 15) {
            do {
                b = *src++;
                n += b;
            } while (b == 255);
        }
        if (n > (uint32_t)(dend - d) || n > (uint32_t)(end - src)) {
            return 0;
        }
        while (n--) {
            *d++ = *src++;
        }
        if (src >= end) {
            break; /* the last sequence has no match */
        }
        off = src[0] | (uint32_t)src[1] << 8;
        src += 2;
        m = (token & 15) + 4;
        if ((token & 15) == 15) {
            do {
                b = *src++;
                m += b;
            } while (b == 255);
        }
        if (off == 0 || off > (uint32_t)(d - dst) || m > (uint32_t)(dend - d)) {
            return 0;
        }
        while (m--) {
            *d = *(d - off);
            d++;
        }
    }
    return (uint32_t)(d - dst);
}

static uint32_t crc32(const uint8_t* p, uint32_t n) {
    static const uint32_t nibble[16] = { 0x00000000, 0x1DB71064, 0x3B6E20C8, 0x26D930AC, 0x76DC4190,
        0x6B6B51F4, 0x4DB26158, 0x5005713C, 0xEDB88320, 0xF00F9344, 0xD6D6A3E8, 0xCB61B38C, 0x9B64C2B0,
        0x86D3D2D4, 0xA00AE278, 0xBDBDF21C };
    uint32_t c = 0xFFFFFFFFu;
    while (n--) {
        c ^= *p++;
        c = nibble[c & 15] ^ (c >> 4);
        c = nibble[c & 15] ^ (c >> 4);
    }
    return ~c;
}

/* The faults one by one instead of all as a HardFault; build_image.py points their vectors at
 * xb_log.c's screen with registers instead of board.c's plain one */
static void fault_enable(void) {
    SCB->SHCSR |= SCB_SHCSR_MEMFAULTENA_Msk | SCB_SHCSR_BUSFAULTENA_Msk | SCB_SHCSR_USGFAULTENA_Msk;
    __DSB();
}

/* The registers of the snapshot and into it: r4-r11, sp, lr, s16-s31, fpscr, then pc */
__attribute__((naked, noreturn)) static void resume(const carma_image_hdr_t* h) {
    __asm volatile(
        "cpsid i               \n" /* an interrupt's stack could reach *h below the new sp */
        "mov r12, r0           \n"
        "ldr r1, [r12, #52]    \n" /* sp */
        "msr msp, r1           \n"
        "isb                   \n"
        "ldr lr, [r12, #56]    \n"
        "ldr r2, [r12, #60]    \n" /* pc */
        "ldr r3, [r12, #128]   \n" /* fpscr */
        "vmsr fpscr, r3        \n"
        "add r3, r12, #64      \n"
        "vldmia r3, {s16-s31}  \n"
        "add r3, r12, #20      \n"
        "ldmia r3, {r4-r11}    \n"
        "orr r2, r2, #1        \n"
        "cpsie i               \n"
        "bx r2                 \n");
}

int main(void) {
    carma_image_hdr_t h;
    const uint8_t* p;
    uint32_t i;

    fault_enable();
    xb_game_board();
    for (i = 0; i < sizeof(h) / 4; i++) {
        ((uint32_t*)&h)[i] = ((const volatile uint32_t*)&carma_image_hdr)[i];
    }
    if (h.magic != 0x474d4943u || h.packed == 0) {
        xb_fatal("this image holds no race: build it with make game-bbf");
    }
    if (crc32((const uint8_t*)h.packed, h.packed_len) != h.packed_crc) {
        xb_fatal("the image is damaged: flash it again");
    }
    p = (const uint8_t*)h.packed;
    for (i = 0; i < h.regions; i++) {
        region_hdr_t r;
        memcpy(&r, p, sizeof(r));
        p += sizeof(r);
        if (lz4_unpack(p, r.packed, (uint8_t*)r.dest, r.raw) != r.raw) {
            xb_fatal("the image does not unpack: flash it again");
        }
        p += (r.packed + 3) & ~3u;
    }
    xb_game_start(h.image_end);
    resume(&h);
}

/* carma_image_hdr_t's offsets as resume() reads them */
_Static_assert(offsetof(carma_image_hdr_t, core) == 20 && offsetof(carma_image_hdr_t, sp) == 52
    && offsetof(carma_image_hdr_t, lr) == 56 && offsetof(carma_image_hdr_t, pc) == 60
    && offsetof(carma_image_hdr_t, fpu) == 64 && offsetof(carma_image_hdr_t, fpscr) == 128
    && offsetof(carma_image_hdr_t, image_end) == 132, "resume() reads these offsets");
