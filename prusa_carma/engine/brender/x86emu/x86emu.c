#include "include/x86emu.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <assert.h>


x86emu_state_t x86_state = { .x87_stack_top = -1 };
x86_reg eax, ebx, ecx, edx, ebp, edi, esi;

#if defined(PRUSA_CARMA) && !defined(CARMA_X87_DOUBLE)
/* prusa_carma: the float x87 stack with tagged magic adds (include/x86emu.h). */
unsigned x87_tag_misuse;

/* The double C = 1.5 * 2^e as bits. */
static uint64_t magic_bits(int e)
{
    return ((uint64_t)(e + 1023) << 52) | ((uint64_t)1 << 51);
}

/* A tagged register used in arithmetic: as plain float C + k + x (the x87 had it exact). */
float x87_untag(x87_reg *r)
{
    double c;
    uint64_t b = magic_bits(r->e) + (uint64_t)(int64_t)r->k;
    memcpy(&c, &b, 8);
    x87_tag_misuse++;
    r->v = (float)(c + (double)r->v);
    r->e = 0;
    r->k = 0;
    return r->v;
}

/* FADD m32: a float 1.5 * 2^e with e >= 20 (fp_conv_d32 .. fp_conv_d8r) tags the register. */
void x87_add_m32(x87_reg *r, uint32_t bits)
{
    const int e = (int)((bits >> 23) & 0xFF) - 127;
    float f;

    if((bits & 0x807FFFFFu) == 0x00400000u && e >= 20 && e <= 60) {
        if(r->e == 0) {
            r->e = (int16_t)e;
            r->k = 0;
            return;
        }
        x87_untag(r); /* a second magic add: not expected */
    }
    memcpy(&f, &bits, 4);
    r->v += f; /* plain, or C + x + f for a tagged register */
}

/* FADD m64: a double 1.5 * 2^e (+ k units of its last place, |k| < 2^24) tags the register. */
void x87_add_m64(x87_reg *r, uint64_t bits)
{
    const int e = (int)((bits >> 52) & 0x7FF) - 1023;
    const int64_t k = (int64_t)(bits & 0xFFFFFFFFFFFFFull) - ((int64_t)1 << 51);
    double d;

    if(!(bits >> 63) && e >= 20 && e <= 60 && k > -(1 << 24) && k < (1 << 24)) {
        if(r->e == 0) {
            r->e = (int16_t)e;
            r->k = (int32_t)k;
            return;
        }
        x87_untag(r); /* a second magic add: not expected */
    }
    memcpy(&d, &bits, 8);
    r->v = (float)((double)r->v + d); /* plain, or C + x + d for a tagged register */
}

/* x87_arith() with a tagged operand: tagged +- plain and plain + tagged stay tagged
 * (C + x + y), plain - tagged would be -C: not expected (as two tagged operands). */
void x87_arith_tagged(x87_reg *d, x87_reg *s, int op)
{
    if(d->e && !s->e) {
        if(op == X87_ADD) {
            d->v += s->v;
            return;
        }
        if(op == X87_SUB) {
            d->v -= s->v;
            return;
        }
    } else if(!d->e && s->e) {
        if(op == X87_ADD) {
            const float v = s->v + d->v;
            *d = *s;
            d->v = v;
            return;
        }
        if(op == X87_SUBR) { /* d = s - d */
            const float v = s->v - d->v;
            *d = *s;
            d->v = v;
            return;
        }
    }
    {
        const float a = d->e ? x87_untag(d) : d->v;
        const float b = s->e ? x87_untag(s) : s->v;
        d->v = op == X87_ADD ? a + b : op == X87_SUB ? a - b : b - a;
    }
}

/* Round to the nearest integer, ties to even, as the x87 in its default mode. */
static int64_t round_even(float s)
{
    if(s >= 8388608.0f || s <= -8388608.0f) /* |s| >= 2^23: already an integer */
        return (s < 2147483648.0f && s >= -2147483648.0f) ? (int64_t)(int32_t)s : (int64_t)s;
    /* volatile: each step rounded to float (no excess precision on a PC's x87) */
    volatile float t;
    if(s >= 0.0f) {
        t = s + 8388608.0f;
        t -= 8388608.0f;
    } else {
        t = s - 8388608.0f;
        t += 8388608.0f;
    }
    return (int32_t)t;
}

/* FSTP m64: the double the x87 would store; for a tagged register C + k + round(x * 2^(52-e)). */
void x87_store_m64(void *dest, const x87_reg *r)
{
    if(r->e) {
        /* 2^(52-e): e is 20..60 (fp_conv_d8r: 60, a scale of 1/256) */
        const float scale = r->e <= 52 ? (float)((uint64_t)1 << (52 - r->e)) : 1.0f / (float)(1u << (r->e - 52));
        uint64_t b = magic_bits(r->e) + (uint64_t)(round_even(r->v * scale) + r->k);
        memcpy(dest, &b, 8);
    } else {
        double d = r->v;
        memcpy(dest, &d, 8);
    }
}

/* FISTP: upstream used round() (ties away from zero) */
int32_t x87_round(float v)
{
    return (int32_t)(v >= 0.0f ? v + 0.5f : v - 0.5f);
}
#endif


// long double* ST_debug(int i)
// {
//     assert(i >= 0);
//     assert(i <= 7);
//     return &x86_state.x87_stack[x86_state.x87_stack_top - i];
// }

// int x86emu_fpu_stack_top()
// {
//     return x86_state.x87_stack_top;
// }

// // float MEM32x(float)
// // {
// //     return 1;
// // }

//void fail()
//{
//    printf("x86emu::fail\n");
//    exit(1);
//}

// void fpu_pop()
// {
//     x86_state.x87_stack[x86_state.x87_stack_top] = 0;
//     x86_state.x87_stack_top--;
//     assert(x86_state.x87_stack_top >= -1);
// }

// x87_operand x87_op_f(float f)
// {
//     x87_operand o;
//     o.type      = X87_OP_FLOAT;
//     o.float_val = f;
//     return o;
// }

// x87_operand x87_op_d(double d)
// {
//     x87_operand o;
//     o.type       = X87_OP_DOUBLE;
//     o.double_val = d;
//     return o;
// }

// x87_operand x87_op_i(int i)
// {
//     x87_operand o;
//     o.type     = X87_OP_ST;
//     o.st_index = i;
//     return o;
// }

// x87_operand x87_op_mem32(void *ptr)
// {
//     x87_operand o;
//     o.type = X87_OP_MEM32;
//     o.mem  = ptr;
//     return o;
// }

// x87_operand x87_op_mem64(void *ptr)
// {
//     x87_operand o;
//     o.type = X87_OP_MEM64;
//     o.mem  = ptr;
//     return o;
// }

// x86_operand x86_op_reg(x86_reg *r)
// {
//     x86_operand o;
//     o.type = X86_OP_REG;
//     o.reg  = r;
//     return o;
// }

// x86_operand x86_op_imm(uint32_t imm)
// {
//     x86_operand o;
//     o.type = X86_OP_IMM;
//     o.imm  = imm;
//     return o;
// }

// x86_operand x86_op_mem32(void *bytes)
// {
//     x86_operand o;
//     o.type        = X86_OP_MEM32;
//     o.mem.ptr_val = bytes;
//     return o;
// }

// x86_operand x86_op_ptr(void *ptr)
// {
//     x86_operand o;
//     o.type = X86_OP_PTR;
//     o.ptr  = ptr;
//     return o;
// }

// x87_operand make_x87_op(unsigned char *bytes, char type)
// {
//     x87_operand o;
//     o.type = type;
//     switch(type) {
//         case X87_OP_FLOAT:
//             memcpy(o.bytes, bytes, 4);
//             break;
//         case X87_OP_DOUBLE:
//             memcpy(o.bytes, bytes, 8);
//             break;
//         case X87_OP_ST:
//             memcpy(o.bytes, bytes, 8);
//             break;
//         default:
//             fail();
//     }
//     return o;
// }

// void fld(x87_operand op)
// {
//     /*
// fld(10)
// 0: 10
// fld(20)
// 0: 10  <- ST(1)
// 1: 20  <- ST(0)
// */

//     switch(op.type) {
//         case X87_OP_ST:

//             x86_state.x87_stack[x86_state.x87_stack_top + 1] = *ST_debug(op.st_index);
//             break;
//         case X87_OP_FLOAT:
//             x86_state.x87_stack[x86_state.x87_stack_top + 1] = op.float_val;
//             break;
//         case X87_OP_DOUBLE:
//             x86_state.x87_stack[x86_state.x87_stack_top + 1] = op.double_val;
//             break;
//         default:
//             fail();
//     }
//     x86_state.x87_stack_top++;
//     assert(x86_state.x87_stack_top < 8);
// }

// void fild(int val)
// {
//     x86_state.x87_stack[x86_state.x87_stack_top + 1] = val;
//     x86_state.x87_stack_top++;
//     assert(x86_state.x87_stack_top < 7);
// }

// void fild_ptr(intptr_t val)
// {
//     x86_state.x87_stack[x86_state.x87_stack_top + 1] = val;
//     x86_state.x87_stack_top++;
//     assert(x86_state.x87_stack_top < 7);
// }

// void fsub(float v)
// {
//     *ST_debug(0) -= v;
// }

// void fsub_2(x87_operand dest, x87_operand src)
// {
//     *ST_debug(dest.st_index) -= *ST_debug(src.st_index);
// }

// void fsubp_2(x87_operand dest, x87_operand src)
// {
//     fsub_2(dest, src);
//     fpu_pop();
// }

// void fmul(float val)
// {
//     *ST_debug(0) *= val;
// }

// void fmul_2(x87_operand dest, x87_operand src)
// {
//     *ST_debug(dest.st_index) *= *ST_debug(src.st_index);
// }

// void fmulp_2(x87_operand dest, x87_operand src)
// {
//     fmul_2(dest, src);
//     fpu_pop();
// }

// void fdivr(float f)
// {
//     *ST_debug(0) = f / *ST_debug(0);
// }

// void fdivrp(int dest, int src)
// {
//     // src is always 0
//     *ST_debug(dest) = *ST_debug(0) / *ST_debug(dest);
//     fpu_pop();
// }

// void fxch(int i)
// {
//     x86_state.x87_swap = *ST_debug(0);
//     *ST_debug(0)          = *ST_debug(i);
//     assert(i <= 7);
//     *ST_debug(i)          = x86_state.x87_swap;
// }



// // void FST(&x87_operand dest)
// // {
// //     switch(dest.type) {
// //         case X87_OP_MEM32:
// //             *(float *)dest.mem = (float)*ST_debug(0);
// //             break;
// //         case X87_OP_MEM64:
// //             *(double *)dest.mem = (double)*ST_debug(0);
// //             break;
// //         case X87_OP_ST:
// //             assert(dest.st_index == 0);
// //             // no op
// //             break;
// //         default:
// //             fail();
// //     }
// // }

// // void FSTP(&x87_operand dest)
// // {
// //     FST(&dest);
// //     fpu_pop();
// // }

// void fadd_st(int dest, int src)
// {
//     *ST_debug(dest) += *ST_debug(src);
// }

// void fadd(x87_operand op)
// {
//     float  f;
//     double d;

//     switch(op.type) {
//         case X87_OP_MEM32:
//             memcpy(&f, op.mem, 4);
//             *ST_debug(0) += f;
//             break;
//         case X87_OP_MEM64:
//             memcpy(&d, op.mem, 8);
//             *ST_debug(0) += d;
//             break;
//         case X87_OP_FLOAT:
//             *ST_debug(0) += op.float_val;
//             break;
//         case X87_OP_DOUBLE:
//             *ST_debug(0) += op.double_val;
//             break;
//         case X87_OP_ST:
//             *ST_debug(op.st_index) += *ST_debug(0);
//             break;
//         default:
//             fail();
//     }
// }

// void faddp(x87_operand op)
// {
//     fadd(op);
//     fpu_pop();
// }

// void mov(x86_operand dest, x86_operand src)
// {
//     void *src_val;
//     int   size;
//     switch(src.type) {
//         case X86_OP_MEM32:
//             src_val = src.mem.ptr_val;
//             size    = 4;
//             break;
//         case X86_OP_REG:
//             src_val = src.reg->bytes;
//             size    = 4;
//             break;
//         case X86_OP_PTR:
//             src_val = src.ptr;
//             size    = 8; // TODO
//             break;
//         case X86_OP_IMM:
//             src_val = &src.imm;
//             size    = 4;
//             break;
//         default:
//             fail();
//     }

//     switch(dest.type) {
//         case X86_OP_REG:
//             memcpy(dest.reg->bytes, src_val, size);
//             break;
//         case X86_OP_MEM32:
//             memcpy(dest.mem.ptr_val, src_val, size);
//             break;
//     }
// }

// void xor_(x86_operand dest, x86_operand src)
// {
//     uint8_t *src_val;
//     int      size;
//     switch(src.type) {
//         case X86_OP_MEM32:
//             src_val = src.mem.ptr_val;
//             size    = 4;
//             break;
//         case X86_OP_REG:
//             src_val = src.reg->bytes;
//             size    = 4;
//             break;
//         case X86_OP_IMM:
//             src_val = &src.imm;
//             size    = 4;
//             break;
//         default:
//             fail();
//     }

//     switch(dest.type) {
//         case X86_OP_REG:
//             for(int i = 0; i < size; i++) {
//                 dest.reg->bytes[i] ^= src_val[i];
//             }
//             break;
//         case X86_OP_MEM32:
//             fail();
//     }
// }

// void cmp(x86_operand dest, x86_operand src)
// {
//     uint8_t *src_val;
//     int      size;
//     switch(src.type) {
//         case X86_OP_MEM32:
//             src_val = src.mem.ptr_val;
//             size    = 4;
//             break;
//         case X86_OP_REG:
//             src_val = src.reg->bytes;
//             size    = 4;
//             break;
//         case X86_OP_IMM:
//             src_val = &src.imm;
//             size    = 4;
//             break;
//         default:
//             fail();
//     }

//     switch(dest.type) {
//         case X86_OP_REG:
//             if(dest.reg->uint_val < *(uint32_t *)src_val) {
//                 x86_state.cf = 1;
//                 x86_state.zf = 0;
//                 //x86_state.sf = 1;
//             } else if(dest.reg->uint_val == *(uint32_t *)src_val) {
//                 x86_state.cf = 0;
//                 x86_state.zf = 1;
//             } else {
//                 x86_state.cf = 0;
//                 x86_state.zf = 0;
//             }
//             break;
//         default:
//             fail();
//     }
// }

// void rcl(x86_operand dest, int count)
// {
//    switch(dest.type) {
//        case X86_OP_REG:
//            while(count != 0) {
//                int msb = dest.reg->v & 0x80000000;
//                // rotate CF flag into lsb
//                dest.reg->v = (dest.reg->v << 1) + x86_state.cf;
//                // rotate msb into CF
//                x86_state.cf = msb;
//                count--;
//            }
//            break;
//        default:
//            fail();
//    }
//}

// void sub(x86_operand dest, x86_operand src)
// {
//     void *src_val;
//     int   size;
//     switch(src.type) {
//         case X86_OP_MEM32:
//             src_val = src.mem.ptr_val;
//             size    = 4;
//             break;
//         case X86_OP_REG:
//             src_val = src.reg->bytes;
//             size    = 4;
//             break;
//         case X86_OP_IMM:
//             src_val = &src.imm;
//             size    = 4;
//             break;
//         default:
//             fail();
//     }
//     switch(dest.type) {
//         case X86_OP_REG:
//             if(*(uint32_t *)src_val > dest.reg->uint_val) {
//                 x86_state.cf = 1;
//             } else {
//                 x86_state.cf = 0;
//             }
//             dest.reg->uint_val -= *(uint32_t *)src_val;
//             break;
//         default:
//             fail();
//     }
// }

// void sbb(x86_operand dest, x86_operand src)
// {
//     void *src_val;
//     int   size;
//     switch(src.type) {
//         case X86_OP_REG:
//             src_val = src.reg->bytes;
//             size    = 4;
//             break;
//         default:
//             fail();
//     }
//     switch(dest.type) {
//         case X86_OP_REG:
//             dest.reg->uint_val = (dest.reg->uint_val - (*(uint32_t *)src_val + x86_state.cf));
//             break;
//         default:
//             fail();
//     }
// }

// void and (x86_operand dest, x86_operand src)
// {
//     void *src_val;
//     int   size;
//     switch(src.type) {
//         case X86_OP_MEM32:
//             src_val = src.mem.ptr_val;
//             size    = 4;
//             break;
//         case X86_OP_REG:
//             src_val = src.reg->bytes;
//             size    = 4;
//             break;
//         case X86_OP_IMM:
//             src_val = &src.imm;
//             break;
//         default:
//             fail();
//     }
//     switch(dest.type) {
//         case X86_OP_REG:
//             dest.reg->uint_val &= *(uint32_t *)src_val;
//             break;
//         case X86_OP_MEM32:
//             *(uint32_t *)dest.mem.ptr_val &= *(uint32_t *)src_val;
//             break;
//         default:
//             fail();
//     }
// }

// void add(x86_operand dest, x86_operand src)
// {
//     void *src_val;
//     switch(src.type) {
//         case X86_OP_MEM32:
//             src_val = src.mem.ptr_val;
//             break;
//         case X86_OP_IMM:
//             src_val = &src.imm;
//             break;
//         case X86_OP_REG:
//             src_val = &src.reg->uint_val;
//             break;
//         default:
//             fail();
//     }
//     switch(dest.type) {
//         case X86_OP_REG:
//             dest.reg->uint_val += *(uint32_t *)src_val;
//             if(dest.reg->uint_val < *(uint32_t *)src_val) {
//                 x86_state.cf = 1;
//             } else {
//                 x86_state.cf = 0;
//             }
//             break;
//         default:
//             fail();
//     }
// }

// void adc(x86_operand dest, x86_operand src) {
//     void *src_val;
//     switch(src.type) {
//         case X86_OP_MEM32:
//             src_val = src.mem.ptr_val;
//             break;
//         case X86_OP_IMM:
//             src_val = &src.imm;
//             break;
//         case X86_OP_REG:
//             src_val = &src.reg->uint_val;
//             break;
//         default:
//             fail();
//     }
//     switch(dest.type) {
//         case X86_OP_REG:
//             dest.reg->uint_val += *(uint32_t *)src_val + x86_state.cf;
//             if(dest.reg->uint_val < *(uint32_t *)src_val) {
//                 x86_state.cf = 1;
//             } else {
//                 x86_state.cf = 0;
//             }
//             break;
//         default:
//             fail();
//     }
// }

// void or (x86_operand dest, x86_operand src)
// {
//     void *src_val;
//     switch(src.type) {
//         case X86_OP_MEM32:
//             src_val = src.mem.ptr_val;
//             break;
//         case X86_OP_REG:
//             src_val = src.reg->bytes;
//             break;
//         case X86_OP_IMM:
//             src_val = &src.imm;
//             break;
//         default:
//             fail();
//     }
//     switch(dest.type) {
//         case X86_OP_REG:
//             dest.reg->uint_val |= *(uint32_t *)src_val;
//             break;
//         default:
//             fail();
//     }
// }

// void shr(x86_operand dest, int count)
// {
//     assert(dest.type == X86_OP_REG);

//     while(count != 0) {
//         x86_state.cf            = dest.reg->uint_val & 1;
//         uint32_t res1 = dest.reg->uint_val / 2; // Unsigned divide
//         uint32_t res2 = dest.reg->uint_val >> 1;
//         if(res1 != res2) {
//             int a = 0;
//         }
//         dest.reg->uint_val = res1;
//         count--;
//     }
// }

// void sar(x86_operand dest, int count)
// {
//     assert(dest.type == X86_OP_REG);
//     int msb = dest.reg->int_val < 0;

//     while(count != 0) {
//         x86_state.cf                = dest.reg->uint_val & 1;
//         dest.reg->int_val = dest.reg->int_val >> 1; // signed divide
//         // if(msb) {
//         //     dest.reg->uint_val |= (1 << 31);
//         // }
//         count--;
//     }
// }

// void shl(x86_operand dest, int count)
// {
//     assert(dest.type == X86_OP_REG);

//     while(count != 0) {
//         x86_state.cf                 = dest.reg->uint_val & 0x80000000; // msb
//         dest.reg->uint_val = dest.reg->uint_val << 1;
//         count--;
//     }
// }

// void ror(x86_operand dest, int count) {
//     int i;
//     for (i = 0; i < count; i++) {
//         int lsb = dest.reg->uint_val & 1;
//         dest.reg->uint_val >>= 1;
//         dest.reg->uint_val += (lsb << 31);
//     }
// }

// void fldi(double d)
// {
//     *ST_debug(0) = d;
// }
