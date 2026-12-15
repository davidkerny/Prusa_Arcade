#ifndef X86_EMU
#define X86_EMU

#include <stdint.h>
#include <math.h>

// enum X86_OP {
//     X86_OP_REG,
//     X86_OP_MEM32,
//     X86_OP_PTR,
//     X86_OP_IMM
// };

// enum {
//     X87_OP_FLOAT,
//     X87_OP_DOUBLE,
//     X87_OP_ST,
//     X87_OP_MEM32,
//     X87_OP_MEM64
// };

typedef struct x86_reg {
    union {
        uint32_t      v;
        int32_t       int_val;
        float         float_val;
        //unsigned char bytes[8];
        struct {
#if BR_ENDIAN_BIG
            uint16_t pad1;
            // "high" byte
            uint8_t h;
            // "low" byte
            uint8_t l;
#else
            // "low" byte
            uint8_t l;
            // "high" byte
            uint8_t h;
#endif
        };
        //uint16_t    short_val[2];
        struct {
#if BR_ENDIAN_BIG
            uint16_t short_high;
            uint16_t short_low;
#else
            uint16_t short_low;
            uint16_t short_high;
#endif
        };
        // these are a bit of a hack to allow 64bit pointers on occasion
        void         *ptr_v;
        uint8_t     *ptr_8;
        uint16_t     *ptr_16;
    };

} x86_reg;

// typedef union x86_mem {
    // uint32_t      uint_val;
    // float         float_val;
    // void *ptr_val;
    // unsigned char bytes[8];

// } x86_mem;

// typedef struct x86_operand {
//     union {
//         x86_reg *reg;
//         x86_mem  mem;
//         void    *ptr;
//         uint32_t imm;
//     };
//     char type;
// } x86_operand;

// typedef struct x87_operand {
//     struct { // union?
//         float         float_val;
//         double        double_val;
//         int           st_index;
//         void         *mem;
//         unsigned char bytes[8];
//     };
//     char type;
// } x87_operand;

// x87_operand x87_op_f(float f);
// x87_operand x87_op_i(int i);
// x87_operand x87_op_mem32(void *ptr);
// x87_operand x87_op_mem64(void *ptr);
// x86_operand x86_op_reg(x86_reg *r);
// x86_operand x86_op_mem32(void *bytes);
// x86_operand x86_op_ptr(void *ptr);
// x86_operand x86_op_imm(uint32_t imm);

// extern x86_reg *eax, *ebx, *ecx, *edx, *esi, *ebp, *edi;
// void            x86emu_init();

// int  x86emu_fpu_stack_top();
// void fld(x87_operand op);
// void fild(int val);
// void fsub(float val);
// void fadd(x87_operand op);
// void fadd_st(int dest, int src);
// void faddp(x87_operand op);
// void fsub_2(x87_operand dest, x87_operand src);
// void fsubp_2(x87_operand dest, x87_operand src);
// void fmul(float);
// void fmul_2(x87_operand dest, x87_operand src);
// void fmulp_2(x87_operand dest, x87_operand src);
// void fdivr(float f);
// void fdivrp(int dest, int src);
// void fxch(int i);
// void fst(x87_operand dest);
// void fstp(x87_operand dest);
// void fldi(double);

// void mov(x86_operand dest, x86_operand src);
// void xor_(x86_operand dest, x86_operand src);
// void cmp(x86_operand dest, x86_operand src);
// void rcl(x86_operand dest, int count);
// void sub(x86_operand dest, x86_operand src);
// void sbb(x86_operand dest, x86_operand src);
// void and (x86_operand dest, x86_operand src);
// void add(x86_operand dest, x86_operand src);
// void adc(x86_operand dest, x86_operand src);
// void or (x86_operand dest, x86_operand src);
// void shr(x86_operand dest, int count);
// void sar(x86_operand dest, int count);
// void shl(x86_operand dest, int count);
// void ror(x86_operand dest, int count);

// hack
// void fild_ptr(intptr_t val);

/*
 * prusa_carma: in a function that sets every register before it reads it (the rasterisers'
 * span loops), X86_LOCAL_REGS declares the registers as locals, so the compiler keeps them in
 * CPU registers instead of a memory access for each (the globals below). Checked per function
 * with -Wmaybe-uninitialized and by make render-test (bit-identical pictures).
 * -DCARMA_GLOBAL_REGS keeps upstream's globals everywhere.
 */
#if defined(PRUSA_CARMA) && !defined(CARMA_GLOBAL_REGS)
/* The flags too (a local x86_state without the x87 stack: such a function uses no FPU macro;
 * one that did would not compile). */
typedef struct x86emu_flags_t {
    int cf;
    int zf;
    int sf;
    int of;
    uint32_t x86_swap;
} x86emu_flags_t;
#define X86_LOCAL_REGS x86_reg eax __attribute__((unused)), ebx __attribute__((unused)), \
    ecx __attribute__((unused)), edx __attribute__((unused)), ebp __attribute__((unused)), \
    esi __attribute__((unused)), edi __attribute__((unused)); \
    x86emu_flags_t x86_state __attribute__((unused))
#else
#define X86_LOCAL_REGS
#endif

#ifdef PRUSA_CARMA
/* 2^n exactly as a float (n from -126 to 127): no int-to-float conversion, which for a
 * 64-bit int is a library call on the M4 */
static inline float x87_pow2f(int n)
{
    union { uint32_t u; float f; } c;
    c.u = (uint32_t)(127 + n) << 23;
    return c.f;
}
#endif

#if defined(PRUSA_CARMA) && !defined(CARMA_X87_DOUBLE)
/*
 * prusa_carma: the x87 stack in single-precision float. Upstream keeps it in long double,
 * which is software double on the M4F (most of the renderer's setup time). The original
 * code converts to fixed point by adding a "magic" constant C = 1.5 * 2^e and storing the
 * sum as a double (its low word is then round(x * 2^(52-e))): that needs double precision,
 * so a register keeps the magic add as a tag (e, plus an extra k units of 2^(e-52) that some
 * 64-bit constants carry) and FSTP64 builds the very double the x87 would have stored, with
 * integer arithmetic. Any other arithmetic on a tagged register is unexpected: it falls back
 * to float (C + x) and counts x87_tag_misuse (the PC tests print it).
 * -DCARMA_X87_DOUBLE builds upstream's long double stack (to compare pictures).
 */
typedef struct x87_reg {
    float v;   /* the value; for a tagged register the value before the magic add */
    int16_t e; /* 0: plain; else the exponent e of the magic constant 1.5 * 2^e added */
    int32_t k; /* units of 2^(e-52) the constant carried on top of 1.5 * 2^e */
} x87_reg;

typedef struct x86emu_state_t {
    x87_reg x87_stack[8];
    x87_reg x87_swap;
    int  x87_stack_top;
    int cf;
    int zf;
    int sf;
    int of;
    uint32_t x86_swap;
} x86emu_state_t;

extern x86emu_state_t x86_state;
extern x86_reg eax, ebx, ecx, edx, ebp, edi, esi;
extern unsigned x87_tag_misuse;

float x87_untag(x87_reg *r);
void x87_add_m32(x87_reg *r, uint32_t bits);
void x87_add_m64(x87_reg *r, uint64_t bits);
void x87_store_m64(void *dest, const x87_reg *r);
int32_t x87_round(float v);

/* The double C = 1.5 * 2^e as bits. */
static inline uint64_t x87_magic_bits(int e)
{
    return ((uint64_t)(e + 1023) << 52) | ((uint64_t)1 << 51);
}

/* Round to the nearest integer, ties to even, as the x87 in its default mode. */
static inline int64_t x87_round_even(float s)
{
    if(s >= 8388608.0f || s <= -8388608.0f) /* |s| >= 2^23: already an integer */
        return (s < 2147483648.0f && s >= -2147483648.0f) ? (int64_t)(int32_t)s : (int64_t)s;
    {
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
}

/* What FADD of the constant (float bits / double bits) to a plain register and then FSTP m64
 * store: x87_add_m32() / x87_add_m64() and x87_store_m64() in one, for the setup code rewritten
 * in plain C (CARMA_C_SETUP), which so stores exactly what the emulated sequence stored. */
static inline uint64_t x87_magic_store_m32(float v, uint32_t cbits)
{
    const int e = (int)((cbits >> 23) & 0xFF) - 127;
    union { uint32_t u; float f; } c;
    union { double d; uint64_t u; } r;

    if((cbits & 0x807FFFFFu) == 0x00400000u && e >= 20 && e <= 60)
        return x87_magic_bits(e) + (uint64_t)x87_round_even(v * x87_pow2f(52 - e));
    c.u = cbits; /* not a magic constant: a plain add */
    r.d = (double)(v + c.f);
    return r.u;
}

static inline uint64_t x87_magic_store_m64(float v, uint64_t cbits)
{
    const int e = (int)((cbits >> 52) & 0x7FF) - 1023;
    const int64_t k = (int64_t)(cbits & 0xFFFFFFFFFFFFFull) - ((int64_t)1 << 51);
    union { uint64_t u; double d; } c, r;

    if(!(cbits >> 63) && e >= 20 && e <= 60 && k > -(1 << 24) && k < (1 << 24))
        return x87_magic_bits(e) + (uint64_t)(x87_round_even(v * x87_pow2f(52 - e)) + (int32_t)k);
    c.u = cbits; /* not a magic constant: a plain add */
    r.d = (double)(float)((double)v + c.d);
    return r.u;
}

/* The triangle setup (pentprim fpsetup.c SETUP_FLOAT) in plain float C instead of the emulated x87
 * sequence, the same operations in the same order: the same results. -DCARMA_X87_SETUP keeps
 * the emulated one (to compare pictures). */
#ifndef CARMA_X87_SETUP
#define CARMA_C_SETUP 1
#endif

/* Add or subtract with a register: a tagged register plus or minus a plain one stays tagged
 * (the x87 code adds offsets to C + x before storing it); anything else is plain float. */
enum { X87_ADD, X87_SUB, X87_SUBR };
void x87_arith_tagged(x87_reg *d, x87_reg *s, int op);
static inline void x87_arith(x87_reg *d, x87_reg *s, int op)
{
    if(!d->e && !s->e) {
        d->v = op == X87_ADD ? d->v + s->v : op == X87_SUB ? d->v - s->v : s->v - d->v;
        return;
    }
    x87_arith_tagged(d, s, op);
}
/* ST(0) - m32: a tagged register stays tagged */
static inline void x87_sub_m32(x87_reg *d, float f)
{
    d->v -= f;
}

// 0-based
#define BYTE2(x) ((unsigned int)x >> (2 << 3)) & 0xff

#define V_(i) x86_state.x87_stack[x86_state.x87_stack_top - (i)]
/* the plain float value of ST(i) (a tagged register becomes plain first) */
#define PV_(i) (V_(i).e ? x87_untag(&V_(i)) : V_(i).v)
#define X87_PUSH(val) \
    do { \
    x87_reg *r_ = &x86_state.x87_stack[++x86_state.x87_stack_top]; \
    r_->v = (val); r_->e = 0; r_->k = 0; \
    } while (0)

#define X87_POP() \
    V_(0).v = 0; V_(0).e = 0; V_(0).k = 0; \
    x86_state.x87_stack_top--;

#define FXCH(i) \
    x86_state.x87_swap = V_(0);\
    V_(0) = V_(i);            \
    V_(i) = x86_state.x87_swap;

#define FLD_ST(i) \
    do { \
    x87_reg v_ = V_(i); \
    x86_state.x87_stack[++x86_state.x87_stack_top] = v_; \
    } while (0);

#define FLD(val_ptr) \
    X87_PUSH(*(float *)&val_ptr);

#define FILD(val) \
    X87_PUSH((float)(int)(val));

#define FSUB(val) \
    x87_sub_m32(&V_(0), *(float *)&val);

#define FSUBR(val) \
    V_(0).v = (val) - PV_(0);

#define FSUBRP_ST(dest, src) \
    x87_arith(&V_(dest), &V_(src), X87_SUBR); \
    X87_POP();

#define FMUL(val) \
    V_(0).v = PV_(0) * *(float *)&val;

#define FMUL_ST(dest, src) \
    V_(dest).v = PV_(dest) * PV_(src);

#define FMUL_0() \
    V_(1).v = PV_(1) * PV_(0); \
    X87_POP();

#define FMULP_ST(dest, src) \
    V_(dest).v = PV_(dest) * PV_(src); \
    X87_POP();

#define FSUB_ST(dest, src) \
    x87_arith(&V_(dest), &V_(src), X87_SUB);

#define FSUBP_ST(dest, src) \
    x87_arith(&V_(dest), &V_(src), X87_SUB); \
    X87_POP();

#define FADD_0() \
    x87_arith(&V_(1), &V_(0), X87_ADD); \
    X87_POP();

#define FADD(val) \
    x87_add_m32(&V_(0), *(uint32_t *)&val);

#define FADD64(val) \
    x87_add_m64(&V_(0), *(uint64_t *)&val);

#define FST(dest) \
    *(float*)dest = PV_(0);

#define FSTP(dest) \
    *(float*)dest = PV_(0); \
    X87_POP();

#define FISTP(dest) \
    *(int32_t*)dest = x87_round(PV_(0)); \
    X87_POP();

#define FABS() \
    V_(0).v = fabsf(PV_(0));

#define FSTP_ST(dest) \
    V_(dest) = V_(0); \
    X87_POP();

#define FSTP64(dest) \
    x87_store_m64(dest, &V_(0)); \
    X87_POP();

#define FDIV(val) \
    V_(0).v = PV_(0) / (val);

#define FDIVR(val) \
    V_(0).v = (val) / PV_(0);

#define FDIVRP_ST(dest, src) \
    V_(dest).v = PV_(src) / PV_(dest); \
    X87_POP();

#define FADD_ST(dest, src) \
    x87_arith(&V_(dest), &V_(src), X87_ADD);

#define FADDP_ST(dest, src) \
    x87_arith(&V_(dest), &V_(src), X87_ADD); \
    X87_POP();

#define FCHS() \
    V_(0).v = -PV_(0);

#else /* upstream: long double stack */
typedef struct x86emu_state_t {
    long double x87_stack[8];
    long double x87_swap;
    int  x87_stack_top;
    int cf;
    int zf;
    int sf;
    int of;
    uint32_t x86_swap;
} x86emu_state_t;

extern x86emu_state_t x86_state;
extern x86_reg eax, ebx, ecx, edx, ebp, edi, esi;

// 0-based
#define BYTE2(x) ((unsigned int)x >> (2 << 3)) & 0xff

#define ST_(i) x86_state.x87_stack[x86_state.x87_stack_top - i]

#define X87_POP() \
    ST_(0) = 0; \
    x86_state.x87_stack_top--;

#define FXCH(i) \
    x86_state.x87_swap = ST_(0);\
    ST_(0) = ST_(i);            \
    ST_(i) = x86_state.x87_swap;

#define FLD_ST(i) \
    do { \
    double v = ST_(i); \
    x86_state.x87_stack[++x86_state.x87_stack_top] = v; \
    } while (0);

#define FLD(val_ptr) \
    x86_state.x87_stack[++x86_state.x87_stack_top] = *(float *)&val_ptr;

#define FILD(val) \
    x86_state.x87_stack[++x86_state.x87_stack_top] = (int)val;

#define FSUB(val) \
    ST_(0) -= *(float *)&val;

#define FSUBR(val) \
    ST_(0) = val - ST_(0);

#define FSUBRP_ST(dest, src) \
    ST_(dest) = ST_(src) - ST_(dest); \
    X87_POP();

#define FMUL(val) \
    ST_(0) *= *(float *)&val;

#define FMUL_ST(dest, src) \
    ST_(dest) *= ST_(src);

// no-operand pops the stack
// https://c9x.me/x86/html/file_module_x86_id_104.html
#define FMUL_0() \
    ST_(1) *= ST_(0); \
    X87_POP();

#define FMULP_ST(dest, src) \
    ST_(dest) *= ST_(src); \
    X87_POP();

#define FSUB_ST(dest, src) \
    ST_(dest) -= ST_(src); \

#define FSUBP_ST(dest, src) \
    ST_(dest) -= ST_(src); \
    X87_POP();

#define FADD_0() \
    ST_(1) += ST_(0); \
    X87_POP();

#define FADD(val) \
    ST_(0) += *(float *)&val;

#define FADD64(val) \
    ST_(0) += *(double *)&val;

#define FST(dest) \
    *(float*)dest = (float)ST_(0);

#define FSTP(dest) \
    *(float*)dest = (float)ST_(0); \
    X87_POP();

#define FISTP(dest) \
    *(int32_t*)dest = round(ST_(0)); \
    X87_POP();

#define FABS() \
    ST_(0) = fabs(ST_(0));

#define FSTP_ST(dest) \
    ST_(dest) = ST_(0); \
    X87_POP();

#define FSTP64(dest) \
    *(double*)dest = (double)ST_(0); \
    X87_POP();

#define FDIV(val) \
    ST_(0) = ST_(0) / val;

#define FDIVR(val) \
    ST_(0) = val / ST_(0);

#define FDIVRP_ST(dest, src) \
    ST_(dest) = ST_(src) / ST_(dest); \
    X87_POP();

#define FADD_ST(dest, src) \
    ST_(dest) += ST_(src); \

#define FADDP_ST(dest, src) \
    ST_(dest) += ST_(src); \
    X87_POP();

#define FCHS() \
    ST_(0) *= -1;

#endif /* PRUSA_CARMA && !CARMA_X87_DOUBLE */

#if defined(PRUSA_CARMA) && !defined(CARMA_GLOBAL_REGS)
/* prusa_carma: a function with X86_LOCAL_REGS that calls a helper still working on the global
 * registers copies each register the helper leaves for it with X86_FROM_GLOBAL(r). */
static inline x86_reg *x86_global_eax(void) { return &eax; }
static inline x86_reg *x86_global_ebx(void) { return &ebx; }
static inline x86_reg *x86_global_ecx(void) { return &ecx; }
static inline x86_reg *x86_global_edx(void) { return &edx; }
static inline x86_reg *x86_global_ebp(void) { return &ebp; }
static inline x86_reg *x86_global_esi(void) { return &esi; }
static inline x86_reg *x86_global_edi(void) { return &edi; }
#define X86_FROM_GLOBAL(r) ((r) = *x86_global_##r())
#else
#define X86_FROM_GLOBAL(r) ((void)0)
#endif

#define CMP(val1, val2) \
    x86_state.cf = val1 < val2; \
    x86_state.zf = val1 == val2;

#define RCL_1(val) \
    do { \
    uint32_t old_cf = x86_state.cf & 1u; \
    uint32_t new_cf = ((val) >> 31) & 1u; \
    /* rotate CF flag into lsb */ \
    val = ((val) << 1) | old_cf; \
    /* rotate msb into CF (single bit) */ \
    x86_state.cf = new_cf; \
    } while(0)

#define ADD_AND_SET_CF(val1, val2) \
    val1 += val2; \
    x86_state.cf = val1 < val2;

#define SUB_AND_SET_CF(val1, val2) \
    x86_state.cf = val1 < val2; \
    val1 -= val2;

#define ADC(val1, val2) \
    do { \
    uint32_t _cf = x86_state.cf & 1u; \
    uint64_t _sum = (uint64_t)(uint32_t)(val1) + (uint32_t)(val2) + _cf; \
    val1 = _sum; \
    x86_state.cf = (_sum >> 32) & 1u; \
    } while (0)

#define SBB(val1, val2) \
    do { \
    uint32_t _cf = x86_state.cf & 1u; \
    uint64_t _sub = (uint64_t)(uint32_t)(val2) + _cf; \
    x86_state.cf = (uint32_t)(val1) < _sub; \
    val1 = (uint32_t)(val1) - (uint32_t)_sub; \
    } while (0)

#define ROR16(dest) \
    x86_state.x86_swap = dest.short_low; \
	dest.short_low = dest.short_high; \
	dest.short_high = x86_state.x86_swap;


#endif
