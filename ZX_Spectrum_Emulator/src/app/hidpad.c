// HID report descriptor parser for gamepads. See hidpad.h.
#include "hidpad.h"

#include <string.h>

#include "input.h"

#define MAX_IDS 16

bool hidpad_parse(const uint8_t *d, uint16_t len, hidpad_layout_t *out) {
    memset(out, 0, sizeof *out);
    uint16_t page = 0, rsize = 0, rcount = 0;
    int32_t lmin = 0, lmax = 0;
    uint8_t rid = 0;
    uint32_t usages[16];
    uint8_t n_usages = 0;
    uint32_t umin = 0, umax = 0;
    bool have_range = false;
    uint16_t offset[MAX_IDS] = { 0 };
    bool is_pad = false;
    int depth = 0;
    int chosen_id = -1; // report id that carries the axes

    uint16_t i = 0;
    while (i < len) {
        const uint8_t b = d[i++];
        if (b == 0xFE) { // long item
            if (i + 1 >= len)
                break;
            i = (uint16_t)(i + 2 + d[i]);
            continue;
        }
        uint8_t sz = b & 3;
        if (sz == 3)
            sz = 4;
        if (i + sz > len)
            break;
        uint32_t v = 0;
        for (uint8_t k = 0; k < sz; k++)
            v |= (uint32_t)d[i + k] << (8 * k);
        int32_t sv = (int32_t)v;
        if (sz == 1) sv = (int8_t)v;
        else if (sz == 2) sv = (int16_t)v;
        i = (uint16_t)(i + sz);
        const uint8_t type = (b >> 2) & 3, tag = b >> 4;

        if (type == 1) { // global
            switch (tag) {
            case 0: page = (uint16_t)v; break;
            case 1: lmin = sv; break;
            case 2: lmax = (lmin >= 0 && sz < 4) ? (int32_t)v : sv; break;
            case 7: rsize = (uint16_t)v; break;
            case 8: rid = (uint8_t)v; break;
            case 9: rcount = (uint16_t)v; break;
            default: break;
            }
        } else if (type == 2) { // local
            const uint32_t full = sz == 4 ? v : ((uint32_t)page << 16) | v;
            if (tag == 0 && n_usages < 16)
                usages[n_usages++] = full;
            else if (tag == 1) { umin = full; have_range = true; }
            else if (tag == 2) { umax = full; have_range = true; }
        } else if (type == 0) { // main
            if (tag == 10) { // collection
                if (depth == 0 && n_usages) {
                    const uint32_t u = usages[0];
                    if (u == 0x00010004u || u == 0x00010005u)
                        is_pad = true; // joystick / gamepad
                }
                depth++;
            } else if (tag == 12) {
                if (depth > 0)
                    depth--;
            } else if (tag == 8) { // input
                uint16_t *off = &offset[rid % MAX_IDS];
                const bool constant = v & 1;
                for (uint16_t k = 0; k < rcount; k++) {
                    uint32_t u = 0;
                    if (n_usages)
                        u = usages[k < n_usages ? k : n_usages - 1];
                    else if (have_range)
                        u = umin + k <= umax ? umin + k : 0;
                    if (!constant && is_pad && (chosen_id < 0 || chosen_id == rid)) {
                        hidpad_field_t f = { .bit = *off, .size = (uint8_t)rsize, .min = lmin, .max = lmax, .present = true };
                        bool used = true;
                        if (u == 0x00010030u && !out->x.present) out->x = f;
                        else if (u == 0x00010031u && !out->y.present) out->y = f;
                        else if (u == 0x00010039u && !out->hat.present) out->hat = f;
                        else if ((u >> 16) == 0x0009 && out->buttons < 12) out->button[out->buttons++] = f;
                        else used = false;
                        if (used && chosen_id < 0)
                            chosen_id = rid;
                    }
                    *off = (uint16_t)(*off + rsize);
                }
            }
            if (tag == 8 || tag == 9 || tag == 11 || tag == 10) {
                n_usages = 0;
                have_range = false;
                umin = umax = 0;
            }
        }
    }
    out->report_id = chosen_id > 0 ? (uint8_t)chosen_id : 0;
    return is_pad && (out->x.present || out->hat.present);
}

static int32_t field(const hidpad_field_t *f, const uint8_t *r, uint16_t len) {
    uint32_t v = 0;
    for (uint8_t k = 0; k < f->size && k < 32; k++) {
        const uint32_t bit = f->bit + k;
        if (bit / 8 >= len)
            break;
        if (r[bit / 8] & (1u << (bit % 8)))
            v |= 1u << k;
    }
    if (f->min < 0 && f->size < 32 && (v & (1u << (f->size - 1))))
        return (int32_t)(v | ~((1u << f->size) - 1)); // sign extend
    return (int32_t)v;
}

static uint8_t axis(const hidpad_field_t *f, const uint8_t *r, uint16_t len, uint8_t neg, uint8_t pos) {
    if (!f->present || f->max <= f->min)
        return 0;
    const int32_t v = field(f, r, len);
    const int32_t q = (f->max - f->min) / 4;
    if (v <= f->min + q)
        return neg;
    if (v >= f->max - q)
        return pos;
    return 0;
}

bool hidpad_decode(const hidpad_layout_t *l, const uint8_t *report, uint16_t len, uint8_t *joy, uint16_t *buttons) {
    if (l->report_id) {
        if (len < 1 || report[0] != l->report_id)
            return false;
        report++;
        len--;
    }
    uint8_t j = 0;
    j |= axis(&l->x, report, len, JOY_L, JOY_R);
    j |= axis(&l->y, report, len, JOY_U, JOY_D);
    if (l->hat.present) {
        const int32_t h = field(&l->hat, report, len) - l->hat.min;
        static const uint8_t dirs[8] = { JOY_U, JOY_U | JOY_R, JOY_R, JOY_R | JOY_D, JOY_D, JOY_D | JOY_L, JOY_L, JOY_L | JOY_U };
        const int32_t range = l->hat.max - l->hat.min + 1;
        if (h >= 0 && h < 8 && (range == 8 || range == 9 || range <= 0))
            j |= dirs[h];
    }
    uint16_t b = 0;
    for (uint8_t k = 0; k < l->buttons; k++)
        if (field(&l->button[k], report, len))
            b |= (uint16_t)(1u << k);
    if (b & 1)
        j |= JOY_F;
    *joy = j;
    *buttons = (uint16_t)(b >> 1);
    return true;
}
