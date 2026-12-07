// TAP / TZX tape deck. See tape.h.
//
// The deck produces the EAR signal as a list of level segments (a pulse = level change
// plus duration), generated lazily whenever the CPU reads port 0xFE. Data is read from
// the drive through a small cache, so tapes of any length work.
#include "tape.h"

#include <string.h>

#include "vfs.h"
#include "zx.h"

#define T_PER_MS 3500u

// Standard ROM timings
#define STD_PILOT 2168
#define STD_SYNC1 667
#define STD_SYNC2 735
#define STD_ZERO  855
#define STD_ONE   1710

typedef enum { B_NONE, B_DATA, B_TONE, B_PULSES, B_DIRECT, B_PAUSE, B_STOP } kind_t;
typedef enum { S_IDLE, S_PILOT, S_SYNC1, S_SYNC2, S_DATA, S_PAUSE1, S_PAUSE2, S_TONE, S_PULSES, S_DIRECT } state_t;

static struct {
    vfs_file_t f;
    bool inserted, tzx;
    uint32_t size;
    uint32_t pos;       // file offset of the next block
    uint32_t loop_pos;  // TZX loop
    uint16_t loop_n;

    // current block
    kind_t kind;
    bool std;           // loadable by the ROM trap
    uint16_t pilot, sync1, sync2, zero, one;
    uint32_t pilot_n;
    uint8_t last_bits;
    uint32_t pause_ms;
    uint32_t data_pos, data_len;
    uint16_t direct_t;

    // generator
    state_t st;
    uint32_t cnt;
    uint32_t byte_i;
    uint8_t bit_i, half, cur_byte, nbits;
    uint32_t pause_rest;
    bool level;
    int32_t edge_t;     // frame T-state of the next level change

    bool playing;       // deck running
    bool at_end;
    bool active;        // a loader polls the EAR
    uint8_t quiet_frames;
    bool instant;
} tp = { .f = -1, .instant = true };

// ---------------------------------------------------------------------------
// File access through a 512 byte cache
// ---------------------------------------------------------------------------

static uint8_t cache[512];
static uint32_t cache_base = 0xFFFFFFFFu, cache_len;

static int rd8(uint32_t pos) {
    if (pos >= tp.size)
        return -1;
    if (pos < cache_base || pos >= cache_base + cache_len) {
        cache_base = pos & ~511u;
        cache_len = 0;
        if (vfs_seek(tp.f, cache_base)) {
            const int32_t n = vfs_read(tp.f, cache, sizeof cache);
            cache_len = n > 0 ? (uint32_t)n : 0;
        }
        if (pos >= cache_base + cache_len)
            return -1;
    }
    return cache[pos - cache_base];
}

static uint8_t rb(uint32_t pos) {
    const int v = rd8(pos);
    return v < 0 ? 0 : (uint8_t)v;
}
static uint16_t rw(uint32_t pos) { return (uint16_t)(rb(pos) | (rb(pos + 1) << 8)); }
static uint32_t r24(uint32_t pos) { return rb(pos) | ((uint32_t)rb(pos + 1) << 8) | ((uint32_t)rb(pos + 2) << 16); }
static uint32_t r32(uint32_t pos) { return r24(pos) | ((uint32_t)rb(pos + 3) << 24); }

// ---------------------------------------------------------------------------
// Block parser
// ---------------------------------------------------------------------------

static void set_std(uint32_t data, uint32_t len, uint32_t pause) {
    tp.kind = B_DATA;
    tp.std = true;
    tp.pilot = STD_PILOT;
    tp.sync1 = STD_SYNC1;
    tp.sync2 = STD_SYNC2;
    tp.zero = STD_ZERO;
    tp.one = STD_ONE;
    tp.pilot_n = (len && rb(data) < 128) ? 8063 : 3223;
    tp.last_bits = 8;
    tp.pause_ms = pause;
    tp.data_pos = data;
    tp.data_len = len;
}

static bool near(uint16_t a, uint16_t b) { return a + 40 >= b && a <= b + 40; }

// Parse the block at tp.pos into the current block and move past it. Metadata blocks are
// skipped. Returns false at the end of the tape.
static bool load_next_block(void) {
    for (int guard = 0; guard < 4096; guard++) {
        const uint32_t p = tp.pos;
        if (p >= tp.size)
            return false;
        tp.std = false;
        if (!tp.tzx) {
            const uint16_t len = rw(p);
            tp.pos = p + 2 + len;
            if (len == 0)
                continue;
            set_std(p + 2, len, 1000);
            return true;
        }
        const uint8_t id = rb(p);
        const uint32_t q = p + 1;
        switch (id) {
        case 0x10:
            set_std(q + 4, rw(q + 2), rw(q));
            tp.pos = q + 4 + rw(q + 2);
            return true;
        case 0x11:
            tp.kind = B_DATA;
            tp.pilot = rw(q);
            tp.sync1 = rw(q + 2);
            tp.sync2 = rw(q + 4);
            tp.zero = rw(q + 6);
            tp.one = rw(q + 8);
            tp.pilot_n = rw(q + 10);
            tp.last_bits = rb(q + 12);
            tp.pause_ms = rw(q + 13);
            tp.data_len = r24(q + 15);
            tp.data_pos = q + 18;
            tp.pos = q + 18 + tp.data_len;
            tp.std = near(tp.pilot, STD_PILOT) && near(tp.sync1, STD_SYNC1) && near(tp.sync2, STD_SYNC2)
                && near(tp.zero, STD_ZERO) && near(tp.one, STD_ONE) && tp.last_bits == 8 && tp.pilot_n >= 3000;
            return true;
        case 0x12:
            tp.kind = B_TONE;
            tp.pilot = rw(q);
            tp.pilot_n = rw(q + 2);
            tp.pos = q + 4;
            return true;
        case 0x13:
            tp.kind = B_PULSES;
            tp.pilot_n = rb(q);
            tp.data_pos = q + 1;
            tp.pos = q + 1 + 2u * tp.pilot_n;
            return true;
        case 0x14:
            tp.kind = B_DATA;
            tp.pilot_n = 0;
            tp.sync1 = tp.sync2 = 0;
            tp.zero = rw(q);
            tp.one = rw(q + 2);
            tp.last_bits = rb(q + 4);
            tp.pause_ms = rw(q + 5);
            tp.data_len = r24(q + 7);
            tp.data_pos = q + 10;
            tp.pos = q + 10 + tp.data_len;
            return true;
        case 0x15:
            tp.kind = B_DIRECT;
            tp.direct_t = rw(q);
            tp.pause_ms = rw(q + 2);
            tp.last_bits = rb(q + 4);
            tp.data_len = r24(q + 5);
            tp.data_pos = q + 8;
            tp.pos = q + 8 + tp.data_len;
            return true;
        case 0x20:
            tp.pause_ms = rw(q);
            tp.pos = q + 2;
            tp.kind = tp.pause_ms ? B_PAUSE : B_STOP;
            return true;
        case 0x2A: // stop the tape if in 48K mode
            tp.pos = q + 4 + r32(q);
            if (zx.model == ZX_48K) {
                tp.kind = B_STOP;
                return true;
            }
            continue;
        case 0x2B: // signal level
            tp.level = rb(q + 4) != 0;
            tp.pos = q + 4 + r32(q);
            continue;
        case 0x24: // loop start
            tp.loop_n = rw(q);
            tp.pos = q + 2;
            tp.loop_pos = tp.pos;
            continue;
        case 0x25: // loop end
            tp.pos = q;
            if (tp.loop_n > 1) {
                tp.loop_n--;
                tp.pos = tp.loop_pos;
            }
            continue;
        case 0x18: case 0x19: tp.pos = q + 4 + r32(q); continue; // CSW, generalized data: unsupported
        case 0x21: tp.pos = q + 1 + rb(q); continue;              // group start
        case 0x22: case 0x27: tp.pos = q; continue;                // group end, return from sequence
        case 0x23: tp.pos = q + 2; continue;                      // jump: ignored
        case 0x26: tp.pos = q + 2 + 2u * rw(q); continue;         // call sequence: ignored
        case 0x28: tp.pos = q + 2 + rw(q); continue;              // select block
        case 0x30: tp.pos = q + 1 + rb(q); continue;              // text
        case 0x31: tp.pos = q + 2 + rb(q + 1); continue;          // message
        case 0x32: tp.pos = q + 2 + rw(q); continue;              // archive info
        case 0x33: tp.pos = q + 1 + 3u * rb(q); continue;         // hardware type
        case 0x34: tp.pos = q + 8; continue;                      // emulation info
        case 0x35: tp.pos = q + 20 + r32(q + 16); continue;       // custom info
        case 0x40: tp.pos = q + 4 + r24(q + 1); continue;         // snapshot
        case 0x5A: tp.pos = q + 9; continue;                      // glue
        default: tp.pos = q + 4 + r32(q); continue;               // TZX 1.10+: DWORD length
        }
    }
    return false;
}

// ---------------------------------------------------------------------------
// Signal generator
// ---------------------------------------------------------------------------

static void begin_block(void) {
    tp.cnt = 0;
    tp.half = 0;
    tp.byte_i = 0;
    tp.bit_i = 0;
    switch (tp.kind) {
    case B_DATA: tp.st = tp.pilot_n ? S_PILOT : S_SYNC1; tp.cnt = tp.pilot_n; break;
    case B_TONE: tp.st = S_TONE; tp.cnt = tp.pilot_n; break;
    case B_PULSES: tp.st = S_PULSES; tp.cnt = 0; break;
    case B_DIRECT: tp.st = S_DIRECT; break;
    case B_PAUSE: tp.st = S_PAUSE1; break;
    default: tp.st = S_IDLE; break;
    }
}

static bool data_next_bit(bool *bit) {
    if (tp.byte_i >= tp.data_len)
        return false;
    if (tp.bit_i == 0) {
        tp.cur_byte = rb(tp.data_pos + tp.byte_i);
        tp.nbits = (tp.byte_i == tp.data_len - 1 && tp.last_bits >= 1 && tp.last_bits <= 8) ? tp.last_bits : 8;
    }
    *bit = (tp.cur_byte >> (7 - tp.bit_i)) & 1;
    return true;
}

static void data_advance_bit(void) {
    if (++tp.bit_i >= tp.nbits) {
        tp.bit_i = 0;
        tp.byte_i++;
    }
}

// Next level segment. false = tape stopped here (stop block or end of tape).
static bool next_segment(uint32_t *dur) {
    for (int guard = 0; guard < 64; guard++) {
        switch (tp.st) {
        case S_IDLE:
            if (!load_next_block()) {
                tp.at_end = true;
                return false;
            }
            if (tp.kind == B_STOP) {
                tp.st = S_IDLE;
                return false;
            }
            begin_block();
            continue;
        case S_PILOT:
            if (tp.cnt) {
                tp.cnt--;
                tp.level = !tp.level;
                *dur = tp.pilot;
                return true;
            }
            tp.st = S_SYNC1;
            continue;
        case S_SYNC1:
            tp.st = S_SYNC2;
            if (tp.sync1) {
                tp.level = !tp.level;
                *dur = tp.sync1;
                return true;
            }
            continue;
        case S_SYNC2:
            tp.st = S_DATA;
            tp.byte_i = 0;
            tp.bit_i = 0;
            tp.half = 0;
            if (tp.sync2) {
                tp.level = !tp.level;
                *dur = tp.sync2;
                return true;
            }
            continue;
        case S_DATA: {
            bool bit;
            if (!data_next_bit(&bit)) {
                tp.st = tp.pause_ms ? S_PAUSE1 : S_IDLE;
                continue;
            }
            tp.level = !tp.level;
            *dur = bit ? tp.one : tp.zero;
            if (++tp.half == 2) {
                tp.half = 0;
                data_advance_bit();
            }
            return true;
        }
        case S_DIRECT: {
            bool bit;
            if (!data_next_bit(&bit)) {
                tp.st = tp.pause_ms ? S_PAUSE1 : S_IDLE;
                continue;
            }
            tp.level = bit;
            *dur = tp.direct_t;
            data_advance_bit();
            return true;
        }
        case S_TONE:
            if (tp.cnt) {
                tp.cnt--;
                tp.level = !tp.level;
                *dur = tp.pilot;
                return true;
            }
            tp.st = S_IDLE;
            continue;
        case S_PULSES:
            if (tp.cnt < tp.pilot_n) {
                tp.level = !tp.level;
                *dur = rw(tp.data_pos + 2 * tp.cnt);
                tp.cnt++;
                return true;
            }
            tp.st = S_IDLE;
            continue;
        case S_PAUSE1: {
            // TZX: one more edge, then low after 1 ms for the rest of the pause
            const uint32_t total = tp.pause_ms * T_PER_MS;
            const uint32_t first = total < T_PER_MS ? total : T_PER_MS;
            tp.level = !tp.level;
            tp.pause_rest = total - first;
            tp.st = tp.pause_rest ? S_PAUSE2 : S_IDLE;
            *dur = first;
            return true;
        }
        case S_PAUSE2:
            tp.level = false;
            *dur = tp.pause_rest;
            tp.st = S_IDLE;
            return true;
        }
    }
    *dur = T_PER_MS;
    return true;
}

static void deck_stop(void) { tp.playing = false; }

static void deck_play(int32_t now) {
    if (tp.at_end || !tp.inserted)
        return;
    if (!tp.playing) {
        tp.playing = true;
        if (tp.edge_t < now)
            tp.edge_t = now;
    }
}

static void advance_to(int32_t t) {
    int guard = 0;
    while (tp.playing && t >= tp.edge_t) {
        uint32_t d;
        if (!next_segment(&d)) {
            deck_stop();
            break;
        }
        if (d == 0)
            d = 1;
        tp.edge_t += (int32_t)d;
        if (++guard > 100000)
            break;
    }
}

// ---------------------------------------------------------------------------
// API
// ---------------------------------------------------------------------------

void tape_eject(void) {
    if (tp.f >= 0)
        vfs_close(tp.f);
    tp.f = -1;
    tp.inserted = false;
    tp.playing = false;
    cache_base = 0xFFFFFFFFu;
}

void tape_rewind(void) {
    tp.pos = tp.tzx ? 10 : 0;
    tp.st = S_IDLE;
    tp.kind = B_NONE;
    tp.level = false;
    tp.edge_t = 0;
    tp.playing = false;
    tp.at_end = false;
    tp.active = false;
    tp.quiet_frames = 0;
    tp.loop_n = 0;
}

bool tape_insert(const char *path) {
    tape_eject();
    tp.f = vfs_open(path, false);
    if (tp.f < 0)
        return false;
    tp.size = vfs_size(tp.f);
    cache_base = 0xFFFFFFFFu;
    tp.tzx = false;
    static const char sig[8] = { 'Z', 'X', 'T', 'a', 'p', 'e', '!', 0x1A };
    if (tp.size >= 10) {
        bool is = true;
        for (int i = 0; i < 8; i++)
            if (rb((uint32_t)i) != (uint8_t)sig[i])
                is = false;
        tp.tzx = is;
    }
    tp.inserted = true;
    tape_rewind();
    return true;
}

bool tape_inserted(void) { return tp.inserted; }
bool tape_playing(void) { return tp.inserted && tp.playing; }
bool tape_at_end(void) { return tp.at_end; }
bool tape_loader_active(void) { return tp.active && tp.playing; }
bool tape_instant(void) { return tp.instant; }
void tape_set_instant(bool on) { tp.instant = on; }

uint8_t tape_percent(void) {
    if (!tp.inserted || tp.size == 0)
        return 0;
    uint32_t p = tp.st == S_IDLE ? tp.pos : tp.data_pos + tp.byte_i;
    if (p > tp.size)
        p = tp.size;
    return (uint8_t)((uint64_t)p * 100u / tp.size);
}

bool tape_ear(uint32_t t) {
    advance_to((int32_t)t);
    return tp.level;
}

// Is the next data block one the ROM can load? Peeks without consuming.
bool tape_trap_wanted(void) {
    if (!tp.inserted || !tp.instant || tp.at_end)
        return false;
    if (tp.st == S_PILOT)
        return tp.kind == B_DATA && tp.std;
    if (tp.st != S_IDLE && tp.st != S_PAUSE1 && tp.st != S_PAUSE2)
        return false;
    // peek
    const uint32_t save_pos = tp.pos, save_lpos = tp.loop_pos;
    const uint16_t save_ln = tp.loop_n;
    const bool save_level = tp.level;
    const kind_t save_kind = tp.kind;
    bool ok = false;
    for (int i = 0; i < 64; i++) {
        if (!load_next_block())
            break;
        if (tp.kind == B_PAUSE || tp.kind == B_STOP)
            continue; // a pause or stop before the block doesn't matter to an instant load
        ok = tp.kind == B_DATA && tp.std;
        break;
    }
    // restore everything the peek touched (block fields are re-parsed later)
    tp.pos = save_pos;
    tp.loop_pos = save_lpos;
    tp.loop_n = save_ln;
    tp.level = save_level;
    tp.kind = save_kind;
    return ok;
}

// The ROM's LD-BYTES (0x0556): A = flag, F carry = load (else verify), IX = address,
// DE = length. Returns with carry set on success. Also does what SA/LD-RET does
// (border back to BORDCR, interrupts on).
void tape_trap_ld_bytes(Z80_STATE *cpu) {
    uint8_t *const rb8 = cpu->registers.byte;
    uint16_t *const rw16 = cpu->registers.word;

    // the current block, if its pilot is already playing, else the next data block
    bool have = tp.st == S_PILOT && tp.kind == B_DATA && tp.std;
    while (!have) {
        if (!load_next_block()) {
            tp.at_end = true;
            break;
        }
        if (tp.kind == B_DATA) {
            have = true;
            break;
        }
    }

    const uint8_t flag = rb8[Z80_A];
    const bool load = rb8[Z80_F] & Z80_C_FLAG;
    uint16_t ix = rw16[Z80_IX], de = rw16[Z80_DE];
    bool ok = false;

    if (have && tp.data_len > 0) {
        uint32_t p = tp.data_pos;
        const uint32_t end = tp.data_pos + tp.data_len;
        uint8_t parity = rb(p++);
        if (parity == flag) {
            ok = true;
            while (de && p < end) {
                const uint8_t b = rb(p++);
                parity ^= b;
                const uint16_t a = ix;
                if (load) {
                    if (a >= 0x4000)
                        zx_page[a >> 14][a & 0x3FFF] = b;
                } else if (zx_page[a >> 14][a & 0x3FFF] != b) {
                    ok = false;
                }
                ix++;
                de--;
            }
            if (de) {
                ok = false; // block shorter than asked for
            } else if (p < end) {
                parity ^= rb(p); // the checksum byte
                if (parity)
                    ok = false;
            } else {
                ok = false; // no checksum byte
            }
        }
    }

    // consumed: the deck sits at the following block
    tp.st = S_IDLE;
    tp.level = false;

    rw16[Z80_IX] = ix;
    rw16[Z80_DE] = de;
    uint8_t f = rb8[Z80_F] & (uint8_t)~Z80_C_FLAG;
    if (ok)
        f |= Z80_C_FLAG;
    else
        f &= (uint8_t)~Z80_Z_FLAG; // like the ROM's error exits
    rb8[Z80_F] = f;
    rb8[Z80_A] = ok ? 0x01 : 0x00;

    // SA/LD-RET: border from BORDCR (23624), EI
    const uint8_t bordcr = zx_page[1][23624 - 0x4000];
    zx.border = (bordcr >> 3) & 7;
    zx.ula_out = (uint8_t)((zx.ula_out & 0xF8) | zx.border);
    cpu->iff1 = cpu->iff2 = 1;

    // RET
    uint16_t sp = rw16[Z80_SP];
    const uint16_t ret = (uint16_t)(zx_page[sp >> 14][sp & 0x3FFF] | (zx_page[((sp + 1) & 0xFFFF) >> 14][(sp + 1) & 0x3FFF] << 8));
    rw16[Z80_SP] = (uint16_t)(sp + 2);
    cpu->pc = ret;
}

void tape_frame_end(uint32_t frame_len) {
    if (!tp.inserted)
        return;
    // A loader polls port 0xFE thousands of times per frame, a keyboard scan a few times.
    const bool busy = zx.fe_reads > 400;
    if (busy) {
        tp.active = true;
        tp.quiet_frames = 0;
        if (!tp.playing && !tp.at_end)
            deck_play((int32_t)frame_len); // starts with the next frame
    } else if (tp.quiet_frames < 255 && ++tp.quiet_frames > 25) {
        tp.active = false;
    }
    if (tp.playing) {
        advance_to((int32_t)frame_len - 1);
        tp.edge_t -= (int32_t)frame_len;
    } else {
        tp.edge_t = 0;
    }
}
