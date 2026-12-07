// PC test runner: the same emulator core and UI, the display is a framebuffer saved as
// PPM, keys and actions come from a script on the command line.
//
//   zxhost ROOT cmd...
//     load PATH          start a game (path on the "drive")
//     model48|model128   power on that model
//     frames N           run N frames (paced as on the printer, but as fast as possible)
//     key K [frames]     hold a key (a..z, 0..9, enter, space, caps, sym) for N frames (5)
//     joy BITS frames    hold Kempston bits (r=1 l=2 d=4 u=8 f=16)
//     shot FILE.ppm      save the display
//     save / qload       quick save / quick load
//     smooth 0|1
//     instant 0|1        ROM trap for standard tape blocks
//     stats              print timing info
//
//   zxhost ROOT app SCRIPT...   the whole firmware loop (see host_plat.c)
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "app.h"
#include "emu.h"
#include "host.h"
#include "sound.h"
#include "tape.h"
#include "video.h"
#include "zx.h"

void vfs_host_set_root(const char *r);

uint8_t host_fb[VID_H][VID_W][3];

// ---------------------------------------------------------------------------
// video port: writes into the framebuffer
// ---------------------------------------------------------------------------

static uint16_t win_x, win_y, win_w, win_h;
static uint32_t win_pos;
static int dma_pending;

static void fb_put(const uint8_t *data, uint32_t len) {
    for (uint32_t i = 0; i + 2 < len; i += 3) {
        const uint32_t px = win_pos++;
        const uint32_t x = win_x + px % win_w, y = win_y + px / win_w;
        if (x < VID_W && y < VID_H) {
            host_fb[y][x][0] = data[i + 2]; // stored as R, G, B
            host_fb[y][x][1] = data[i + 1];
            host_fb[y][x][2] = data[i];
        }
    }
}

void vport_window(uint16_t x, uint16_t y, uint16_t w, uint16_t h) {
    win_x = x;
    win_y = y;
    win_w = w;
    win_h = h;
    win_pos = 0;
}

void vport_dma(const uint8_t *data, uint32_t len) {
    fb_put(data, len);
    dma_pending++;
}

void lcd_write_bytes_dma(const uint8_t *data, uint32_t len) { fb_put(data, len); }

uint32_t vport_irq_save(void) { return 0; }
void vport_irq_restore(uint32_t s) { (void)s; }

void host_video_drain(void) {
    while (dma_pending) {
        dma_pending--;
        video_dma_done();
    }
}


void host_shot(const char *file) {
    FILE *f = fopen(file, "wb");
    if (!f) {
        perror(file);
        return;
    }
    fprintf(f, "P6\n%d %d\n255\n", VID_W, VID_H);
    fwrite(host_fb, 1, sizeof host_fb, f);
    fclose(f);
}

// ---------------------------------------------------------------------------

static uint8_t rom_mem[0x8000];
static uint8_t ram[8][0x4000];

static uint8_t key_by_name(const char *s) {
    static const struct {
        const char *n;
        uint8_t k;
    } named[] = { { "enter", ZXK_ENTER }, { "space", ZXK_SPACE }, { "caps", ZXK_CAPS }, { "sym", ZXK_SYM } };
    for (unsigned i = 0; i < sizeof named / sizeof named[0]; i++)
        if (!strcmp(s, named[i].n))
            return named[i].k;
    static const char rows[8][6] = { "#zxcv", "asdfg", "qwert", "12345", "09876", "poiuy", "@lkjh", "_#mnb" };
    if (strlen(s) == 1)
        for (int r = 0; r < 8; r++)
            for (int b = 0; b < 5; b++)
                if (rows[r][b] == s[0] && s[0] != '#' && s[0] != '@' && s[0] != '_')
                    return (uint8_t)(r * 8 + b);
    return ZXK_NONE;
}

static uint8_t held_key = ZXK_NONE;
static uint8_t held_joy;
static long frames_total, fast_total;

static void run(int n) {
    for (int i = 0; i < n; i++) {
        zx_keys_clear();
        zx_key(held_key, true);
        zx.kempston = held_joy;
        emu_apply_typed_keys();
        const bool fast = emu_frame();
        frames_total++;
        if (fast)
            fast_total++;
        if (!fast || (frames_total % 25) == 0) {
            video_frame_end();
            host_video_drain();
        }
        uint8_t tmp[1024];
        while (sound_pop(tmp, sizeof tmp)) {
        }
    }
}

int main(int argc, char **argv) {
    if (argc < 2) {
        fprintf(stderr, "usage: %s ROOT cmd...\n", argv[0]);
        return 2;
    }
    vfs_host_set_root(argv[1]);
    uint8_t *banks[8];
    for (int i = 0; i < 8; i++)
        banks[i] = ram[i];
    emu_init(rom_mem, banks);
    if (!emu_power_on(ZX_48K))
        fprintf(stderr, "power on: %s\n", emu_error());

    if (argc > 2 && !strcmp(argv[2], "app")) {
        host_script(argv + 3, argc - 3);
        app_run();
        return 0;
    }

    const clock_t c0 = clock();
    for (int i = 2; i < argc; i++) {
        const char *c = argv[i];
        if (!strcmp(c, "load") && i + 1 < argc) {
            if (!emu_launch(argv[++i], MODEL_AUTO))
                fprintf(stderr, "load %s: %s\n", argv[i], emu_error());
        } else if (!strcmp(c, "model48")) {
            emu_power_on(ZX_48K);
        } else if (!strcmp(c, "model128")) {
            if (!emu_power_on(ZX_128K))
                fprintf(stderr, "%s\n", emu_error());
        } else if (!strcmp(c, "frames") && i + 1 < argc) {
            run(atoi(argv[++i]));
        } else if (!strcmp(c, "key") && i + 1 < argc) {
            held_key = key_by_name(argv[++i]);
            int n = 5;
            if (i + 1 < argc && argv[i + 1][0] >= '0' && argv[i + 1][0] <= '9')
                n = atoi(argv[++i]);
            run(n);
            held_key = ZXK_NONE;
            run(5);
        } else if (!strcmp(c, "joy") && i + 2 < argc) {
            held_joy = (uint8_t)atoi(argv[++i]);
            run(atoi(argv[++i]));
            held_joy = 0;
        } else if (!strcmp(c, "shot") && i + 1 < argc) {
            video_invalidate();
            video_frame_end();
            host_video_drain();
            host_shot(argv[++i]);
        } else if (!strcmp(c, "save")) {
            printf("save: %d\n", emu_quick_save());
        } else if (!strcmp(c, "qload")) {
            printf("qload: %d\n", emu_quick_load());
        } else if (!strcmp(c, "instant") && i + 1 < argc) {
            tape_set_instant(atoi(argv[++i]) != 0);
        } else if (!strcmp(c, "smooth") && i + 1 < argc) {
            video_set_smooth(atoi(argv[++i]) != 0);
        } else if (!strcmp(c, "stats")) {
            const double s = (double)(clock() - c0) / CLOCKS_PER_SEC;
            printf("frames %ld (fast %ld), %.2f s CPU, PC=%04X tape %d%% playing=%d end=%d\n", frames_total, fast_total, s,
                   zx.cpu.pc, tape_percent(), tape_playing(), tape_at_end());
        } else {
            fprintf(stderr, "unknown command %s\n", c);
            return 2;
        }
    }
    return 0;
}
