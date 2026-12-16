#ifndef COMMON_H
#define COMMON_H

#include <stdint.h>

#define DRAW_LR           0
#define DRAW_RL           1
#define NON_WRAPPED       0
#define WRAPPED           1

#define DIR_F 0
#define DIR_B 1

typedef enum {
    eBlend_no,
    eBlend_yes
} tBlend_enabled;

typedef enum {
    eFog_no,
    eFog_yes,
} tFog_enabled;

// To deal with 32 / 64 pointer manipulation issues,
// we only add the base texture pointer when accessing pixels
#define WORK_COLOUR_BASE 0
#define WORK_DEPTH_BASE 0
#define WORK_TEXTURE_BASE 0
#define WORK_SHADE_BASE 0

static uint32_t low_bit_mask[] = {
	0,
	0,
	0,
	0x7,    // 2^3 = 8
	0xf,   // 2^4 = 16
	0x1f,   // 2^5 = 32
	0x3f,   // 2^6 = 64
	0x7f,   // 2^7 = 128
	0xff    // 2^8 = 256
 };

static void MAKE_N_LOW_BIT_MASK(uint32_t *name, int n) {
	*name = low_bit_mask[n];
}

// Helpers for conditional logic based on directional

#define ADC_D(op1, op2, dirn) \
    if (dirn == DIR_F) { \
        ADC(op1, op2); \
    } else { \
        SBB(op1, op2); \
    }

#define ADD_D(op1, op2, dirn) \
    if (dirn == DIR_F) { \
        op1 += op2; \
    } else { \
        op1 -= op2; \
    }

#define ADD_SET_CF_D(op1, op2, dirn) \
    if (dirn == DIR_F) { \
        ADD_AND_SET_CF(op1, op2); \
    } else { \
        SUB_AND_SET_CF(op1, op2); \
    }

#define INC_D(op1, dirn) \
    if (dirn == DIR_F) { \
        op1++; \
    } else { \
        op1--; \
    }

#define JG_D(val, label, dirn) \
    if ((dirn == DIR_F && val > 0) || (dirn == DIR_B && val < 0)) { \
        goto label; \
    }

#define JL_D(val, label, dirn) \
    if ((dirn == DIR_F && val < 0) || (dirn == DIR_B && val > 0)) { \
        goto label; \
    }

#define JLE_D(val, label, dirn) \
    if ((dirn == DIR_F && val <= 0) || (dirn == DIR_B && val >= 0)) { \
        goto label; \
    }

/*
 * x86-style effective address for word accesses:
 * [base_off + 2*idx], with idx interpreted as raw 32-bit register bits.
 */
#define X86_WORD_EA(base_off, idx_bits) \
    ((uint32_t)(base_off) + (((uint32_t)(idx_bits)) << 1))

#define DEPTH_READ16(base_ptr, base_off, idx_bits) \
    (*(uint16_t *)((uint8_t *)(base_ptr) + X86_WORD_EA((base_off), (idx_bits))))

#define DEPTH_WRITE16(base_ptr, base_off, idx_bits, val16) \
    do { \
        *(uint16_t *)((uint8_t *)(base_ptr) + X86_WORD_EA((base_off), (idx_bits))) = (uint16_t)(val16); \
    } while (0)

#ifndef PRUSA_CARMA
#define CARMA_NO_IVOPTS
#define CARMA_SPAN_INLINE
#else
/* -DCARMA_X86_SPANS keeps the transliterated span loops (to compare pictures over many frames) */
#ifndef CARMA_X86_SPANS
#define CARMA_C_SPANS 1
/* a span function inlined at each call, so its scan directions are constants there */
#define CARMA_SPAN_INLINE __attribute__((always_inline))
#else
#define CARMA_SPAN_INLINE
#endif
/*
 * prusa_carma: helpers of the span loops rewritten in plain C (zb8p2*.c ...). z is 16.16
 * "rotated" (integer part in the low half, fraction in the high half) and steps by a rotated
 * delta with the carry out added back in: x86 add + adc (forwards) or sub + sbb (backwards).
 */
static inline uint32_t carma_zstep(uint32_t z, uint32_t dz, int dirn)
{
    if (dirn == DIR_F) {
        uint32_t t = z + dz;
        return t + (t < dz);
    }
    return z - dz - (z < dz);
}

/* GCC's induction-variable optimisation can turn a span's index into two pointers and an end
 * value that no longer fit the M4's registers (make m4-count tells): off where that happens */
#define CARMA_NO_IVOPTS __attribute__((optimize("no-ivopts")))

#ifdef CARMA_C_SETUP
/* The rasterisers' x87 sequence for the first scanline's colour and depth offsets (FILD base,
 * t_y and strides; base - 1 + stride * (t_y - 1), base - 2 + depth stride * (t_y - 1); fp_conv_d
 * added; FSTP m64) in float C, stored by the emulation's own code: the same 64 bits. A macro:
 * work, workspace and fp_* are declared after common.h in some files. */
#define CARMA_SCAN_ADDRESSES() \
    do { \
        const float ty1_ = (float)(int)workspace.t_y - fp_one; \
        uint64_t q_ = x87_magic_store_m32(((float)(int)WORK_COLOUR_BASE - fp_one) + \
            (float)(int)work.colour.stride_b * ty1_, fp_conv_d); \
        __builtin_memcpy(&workspace.scanAddress_double, &q_, 8); \
        q_ = x87_magic_store_m32(((float)(int)WORK_DEPTH_BASE - fp_two) + \
            (float)(int)work.depth.stride_b * ty1_, fp_conv_d); \
        __builtin_memcpy(&workspace.depthAddress_double, &q_, 8); \
    } while (0)
#endif

/* the colour row and depth row of a span: the x86 code's offsets added to the bases */
#define CARMA_COLOUR_ROW(off) ((uint8_t *)work.colour.base + (uint32_t)(off))
#define CARMA_DEPTH_ROW(off) ((uint16_t *)((uint8_t *)work.depth.base + (uint32_t)(off)))
#endif

#endif
