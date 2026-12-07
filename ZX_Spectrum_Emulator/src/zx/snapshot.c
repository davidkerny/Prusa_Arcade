// .Z80 and .SNA snapshots. See snapshot.h.
#include "snapshot.h"

#include <string.h>

#include "sound.h"
#include "vfs.h"

// ---------------------------------------------------------------------------
// Buffered reader
// ---------------------------------------------------------------------------

typedef struct {
    vfs_file_t f;
    uint32_t size, pos;
    uint8_t buf[512];
    uint32_t base, len;
} reader_t;

static reader_t rd;

static bool r_open(const char *path) {
    rd.f = vfs_open(path, false);
    if (rd.f < 0)
        return false;
    rd.size = vfs_size(rd.f);
    rd.pos = 0;
    rd.base = 0xFFFFFFFFu;
    rd.len = 0;
    return true;
}

static void r_close(void) {
    if (rd.f >= 0)
        vfs_close(rd.f);
    rd.f = -1;
}

static int r_byte(void) {
    if (rd.pos >= rd.size)
        return -1;
    if (rd.pos < rd.base || rd.pos >= rd.base + rd.len) {
        rd.base = rd.pos & ~511u;
        rd.len = 0;
        if (vfs_seek(rd.f, rd.base)) {
            const int32_t n = vfs_read(rd.f, rd.buf, sizeof rd.buf);
            rd.len = n > 0 ? (uint32_t)n : 0;
        }
        if (rd.pos >= rd.base + rd.len)
            return -1;
    }
    return rd.buf[rd.pos++ - rd.base];
}

static bool r_bytes(uint8_t *dst, uint32_t n) {
    for (uint32_t i = 0; i < n; i++) {
        const int b = r_byte();
        if (b < 0)
            return false;
        dst[i] = (uint8_t)b;
    }
    return true;
}

// ---------------------------------------------------------------------------
// Helpers
// ---------------------------------------------------------------------------

#define REG8(r)  zx.cpu.registers.byte[r]
#define REG16(r) zx.cpu.registers.word[r]

static uint16_t le16(const uint8_t *p) { return (uint16_t)(p[0] | (p[1] << 8)); }

static bool ends_with(const char *s, const char *ext) {
    size_t n = strlen(s), m = strlen(ext);
    if (n < m)
        return false;
    for (size_t i = 0; i < m; i++) {
        char a = s[n - m + i], b = ext[i];
        if (a >= 'A' && a <= 'Z')
            a = (char)(a - 'A' + 'a');
        if (a != b)
            return false;
    }
    return true;
}

static void set_border(uint8_t b) {
    zx.border = b & 7;
    zx.border_at_start = zx.border;
    zx.ula_out = (uint8_t)((zx.ula_out & 0xF8) | zx.border);
}

// ---------------------------------------------------------------------------
// .Z80
// ---------------------------------------------------------------------------

// header: the 30 byte v1 header followed by the extended header (if any)
static uint8_t hdr[30 + 2 + 54 + 1];

static bool z80_header(zx_model_t *model, uint32_t *data_at, int *version) {
    if (!r_bytes(hdr, 30))
        return false;
    if (le16(hdr + 6) != 0) {
        *version = 1;
        *model = ZX_48K;
        *data_at = 30;
        return true;
    }
    if (!r_bytes(hdr + 30, 2))
        return false;
    const uint16_t ext = le16(hdr + 30);
    if (ext != 23 && ext != 54 && ext != 55)
        return false;
    if (!r_bytes(hdr + 32, ext))
        return false;
    *version = ext == 23 ? 2 : 3;
    const uint8_t hw = hdr[34];
    const bool is128 = (*version == 2) ? (hw == 3 || hw == 4) : (hw >= 4 && hw != 9 && hw <= 13);
    *model = is128 ? ZX_128K : ZX_48K;
    *data_at = 32 + ext;
    return true;
}

// Decompress (ED ED nn bb) into dst. src_len = compressed length, or 0xFFFF = 16 KB raw.
static bool z80_block(uint8_t *dst, uint32_t dst_len, uint32_t src_len) {
    uint32_t o = 0, used = 0;
    if (src_len == 0xFFFF)
        return r_bytes(dst, dst_len);
    while (o < dst_len) {
        if (used >= src_len)
            break;
        int b = r_byte();
        if (b < 0)
            break;
        used++;
        if (b == 0xED) {
            const int b2 = r_byte();
            if (b2 < 0)
                break;
            used++;
            if (b2 == 0xED) {
                const int n = r_byte(), v = r_byte();
                if (n < 0 || v < 0)
                    break;
                used += 2;
                for (int i = 0; i < n && o < dst_len; i++)
                    dst[o++] = (uint8_t)v;
            } else {
                dst[o++] = 0xED;
                if (o < dst_len)
                    dst[o++] = (uint8_t)b2;
            }
        } else {
            dst[o++] = (uint8_t)b;
        }
    }
    // skip what remains of the block
    rd.pos += src_len > used ? src_len - used : 0;
    return o == dst_len;
}

static bool z80_load(void) {
    zx_model_t model;
    uint32_t data_at;
    int ver;
    rd.pos = 0;
    if (!z80_header(&model, &data_at, &ver) || model != zx.model)
        return false;

    REG8(Z80_A) = hdr[0];
    REG8(Z80_F) = hdr[1];
    REG16(Z80_BC) = le16(hdr + 2);
    REG16(Z80_HL) = le16(hdr + 4);
    REG16(Z80_SP) = le16(hdr + 8);
    zx.cpu.i = hdr[10];
    uint8_t f1 = hdr[12] == 0xFF ? 1 : hdr[12];
    zx.cpu.r = (hdr[11] & 0x7F) | ((f1 & 1) << 7);
    set_border((f1 >> 1) & 7);
    REG16(Z80_DE) = le16(hdr + 13);
    zx.cpu.alternates[Z80_BC] = le16(hdr + 15);
    zx.cpu.alternates[Z80_DE] = le16(hdr + 17);
    zx.cpu.alternates[Z80_HL] = le16(hdr + 19);
    zx.cpu.alternates[Z80_AF] = (uint16_t)((hdr[21] << 8) | hdr[22]);
    REG16(Z80_IY) = le16(hdr + 23);
    REG16(Z80_IX) = le16(hdr + 25);
    zx.cpu.iff1 = hdr[27] ? 1 : 0;
    zx.cpu.iff2 = hdr[28] ? 1 : 0;
    zx.cpu.im = hdr[29] & 3;
    if (zx.cpu.im > 2)
        zx.cpu.im = 2;

    rd.pos = data_at;
    if (ver == 1) {
        zx.cpu.pc = le16(hdr + 6);
        if (f1 & 0x20) {
            // one compressed 48 KB stream for 0x4000-0xFFFF (banks 5, 2, 0); runs may
            // cross the bank boundaries
            static const uint8_t order[3] = { 5, 2, 0 };
            uint32_t o = 0;
            while (o < 0xC000) {
                const int b = r_byte();
                if (b < 0)
                    break;
                int n = 1, v = b;
                if (b == 0xED) {
                    const int b2 = r_byte();
                    if (b2 == 0xED) {
                        n = r_byte();
                        v = r_byte();
                        if (n < 0 || v < 0)
                            break;
                    } else {
                        zx.bank[order[o >> 14]][o & 0x3FFF] = 0xED;
                        o++;
                        if (b2 < 0 || o >= 0xC000)
                            break;
                        v = b2;
                    }
                }
                for (int i = 0; i < n && o < 0xC000; i++, o++)
                    zx.bank[order[o >> 14]][o & 0x3FFF] = (uint8_t)v;
            }
            if (o < 0xC000)
                return false;
        } else {
            if (!r_bytes(zx.bank[5], 0x4000) || !r_bytes(zx.bank[2], 0x4000) || !r_bytes(zx.bank[0], 0x4000))
                return false;
        }
        return true;
    }

    zx.cpu.pc = le16(hdr + 32);
    if (model == ZX_128K) {
        zx.paging_locked = false;
        zx_set_7ffd(hdr[35]);
        uint8_t regs[16];
        memcpy(regs, hdr + 39, 16);
        sound_ay_set_regs(regs, hdr[38]);
    }

    int loaded = 0;
    while (rd.pos + 3 <= rd.size) {
        uint8_t bh[3];
        if (!r_bytes(bh, 3))
            break;
        const uint16_t len = le16(bh);
        const uint8_t page = bh[2];
        int bank = -1;
        if (model == ZX_128K) {
            if (page >= 3 && page <= 10)
                bank = page - 3;
        } else {
            if (page == 4) bank = 2;
            else if (page == 5) bank = 0;
            else if (page == 8) bank = 5;
        }
        if (bank < 0) {
            rd.pos += len == 0xFFFF ? 0x4000 : len;
            continue;
        }
        if (!z80_block(zx.bank[bank], 0x4000, len))
            return false;
        loaded++;
    }
    return loaded >= 3;
}

// ---------------------------------------------------------------------------
// .SNA
// ---------------------------------------------------------------------------

static bool sna_load(void) {
    uint8_t h[27];
    rd.pos = 0;
    if (!r_bytes(h, 27))
        return false;
    zx.cpu.i = h[0];
    zx.cpu.alternates[Z80_HL] = le16(h + 1);
    zx.cpu.alternates[Z80_DE] = le16(h + 3);
    zx.cpu.alternates[Z80_BC] = le16(h + 5);
    zx.cpu.alternates[Z80_AF] = le16(h + 7);
    REG16(Z80_HL) = le16(h + 9);
    REG16(Z80_DE) = le16(h + 11);
    REG16(Z80_BC) = le16(h + 13);
    REG16(Z80_IY) = le16(h + 15);
    REG16(Z80_IX) = le16(h + 17);
    zx.cpu.iff1 = zx.cpu.iff2 = (h[19] & 4) ? 1 : 0;
    zx.cpu.r = h[20];
    REG16(Z80_AF) = le16(h + 21);
    REG16(Z80_SP) = le16(h + 23);
    zx.cpu.im = h[25] > 2 ? 2 : h[25];
    set_border(h[26]);

    if (!r_bytes(zx.bank[5], 0x4000) || !r_bytes(zx.bank[2], 0x4000))
        return false;

    if (zx.model == ZX_48K) {
        if (!r_bytes(zx.bank[0], 0x4000))
            return false;
        // PC is on the stack (the snapshot was taken inside an interrupt: RETN)
        uint16_t sp = REG16(Z80_SP);
        zx.cpu.pc = zx_page[sp >> 14][sp & 0x3FFF] | (zx_page[((sp + 1) & 0xFFFF) >> 14][(sp + 1) & 0x3FFF] << 8);
        REG16(Z80_SP) = (uint16_t)(sp + 2);
        return true;
    }

    // 128K: third 16 KB block is the bank paged at 0xC000, then PC, 7FFD, TR-DOS flag,
    // then the remaining banks in ascending order.
    static uint8_t tmp_hdr[4];
    const uint32_t third = rd.pos;
    rd.pos = third + 0x4000;
    if (!r_bytes(tmp_hdr, 4))
        return false;
    zx.cpu.pc = le16(tmp_hdr);
    const uint8_t p7ffd = tmp_hdr[2];
    const uint8_t top = p7ffd & 7;
    rd.pos = third;
    if (!r_bytes(zx.bank[top], 0x4000))
        return false;
    rd.pos = third + 0x4000 + 4;
    for (int b = 0; b < 8; b++) {
        if (b == 5 || b == 2 || b == top)
            continue;
        if (!r_bytes(zx.bank[b], 0x4000))
            return false;
    }
    zx.paging_locked = false;
    zx_set_7ffd(p7ffd);
    return true;
}

bool snap_probe(const char *path, zx_model_t *model) {
    if (!r_open(path))
        return false;
    bool ok = false;
    if (ends_with(path, ".z80")) {
        uint32_t at;
        int ver;
        ok = z80_header(model, &at, &ver);
    } else if (ends_with(path, ".sna")) {
        if (rd.size == 49179) {
            *model = ZX_48K;
            ok = true;
        } else if (rd.size == 131103 || rd.size == 147487) {
            *model = ZX_128K;
            ok = true;
        }
    }
    r_close();
    return ok;
}

bool snap_load(const char *path) {
    if (!r_open(path))
        return false;
    bool ok = false;
    if (ends_with(path, ".z80"))
        ok = z80_load();
    else if (ends_with(path, ".sna"))
        ok = sna_load();
    r_close();
    zx.frame_t = 0;
    return ok;
}

// ---------------------------------------------------------------------------
// Save .SNA
// ---------------------------------------------------------------------------

static void put16(uint8_t *p, uint16_t v) {
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
}

bool snap_save_sna(const char *path) {
    uint8_t h[27];
    uint16_t sp = REG16(Z80_SP);
    const bool is48 = zx.model == ZX_48K;
    uint8_t saved[2] = { 0, 0 };
    uint16_t pushed_at = 0;

    if (is48) {
        // 48K .SNA keeps PC on the stack
        sp = (uint16_t)(sp - 2);
        pushed_at = sp;
        for (int i = 0; i < 2; i++) {
            const uint16_t a = (uint16_t)(sp + i);
            uint8_t *m = &zx_page[a >> 14][a & 0x3FFF];
            saved[i] = *m;
            if (a >= 0x4000)
                *m = (uint8_t)(i ? zx.cpu.pc >> 8 : zx.cpu.pc);
        }
    }

    h[0] = (uint8_t)zx.cpu.i;
    put16(h + 1, zx.cpu.alternates[Z80_HL]);
    put16(h + 3, zx.cpu.alternates[Z80_DE]);
    put16(h + 5, zx.cpu.alternates[Z80_BC]);
    put16(h + 7, zx.cpu.alternates[Z80_AF]);
    put16(h + 9, REG16(Z80_HL));
    put16(h + 11, REG16(Z80_DE));
    put16(h + 13, REG16(Z80_BC));
    put16(h + 15, REG16(Z80_IY));
    put16(h + 17, REG16(Z80_IX));
    h[19] = zx.cpu.iff2 ? 4 : 0;
    h[20] = (uint8_t)zx.cpu.r;
    put16(h + 21, REG16(Z80_AF));
    put16(h + 23, sp);
    h[25] = (uint8_t)zx.cpu.im;
    h[26] = zx.border;

    bool ok = false;
    const vfs_file_t f = vfs_open(path, true);
    if (f >= 0) {
        ok = vfs_write(f, h, 27) == 27;
        const uint8_t top = is48 ? 0 : (zx.port_7ffd & 7);
        ok = ok && vfs_write(f, zx.bank[5], 0x4000) == 0x4000;
        ok = ok && vfs_write(f, zx.bank[2], 0x4000) == 0x4000;
        ok = ok && vfs_write(f, zx.bank[top], 0x4000) == 0x4000;
        if (!is48) {
            uint8_t t[4];
            put16(t, (uint16_t)zx.cpu.pc);
            t[2] = zx.port_7ffd;
            t[3] = 0;
            ok = ok && vfs_write(f, t, 4) == 4;
            for (int b = 0; b < 8 && ok; b++) {
                if (b == 5 || b == 2 || b == top)
                    continue;
                ok = vfs_write(f, zx.bank[b], 0x4000) == 0x4000;
            }
        }
        vfs_close(f);
    }

    if (is48) {
        for (int i = 0; i < 2; i++) {
            const uint16_t a = (uint16_t)(pushed_at + i);
            if (a >= 0x4000)
                zx_page[a >> 14][a & 0x3FFF] = saved[i];
        }
    }
    return ok;
}
