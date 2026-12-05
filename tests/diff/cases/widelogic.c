/* widelogic — 32-bit logic mixing a rotate built from two shifts with a
 * second read of the same global, an exclusive-or whose operand is a
 * widened boolean, and multiplies by a factor that folds to 0 or 1 only
 * after the front end; a five-byte frame that homes an IY argument; and a
 * 16-bit add of a constant to a value held in a non-pair register couple;
 * and in-place shifts of a value whose final high byte is known to be zero.
 * Differential vs host.
 */
#include "harness.h"

volatile i32 ga = 1;
volatile i32 gb = -128;
volatile u16 gc = 0;
volatile u16 gd = 10;
volatile u16 ge = 128;
volatile i32 gf = 127;
volatile u16 gg = 0x8421;

static i32 rot_or(void)    { return (i32)(((u32)gb << 4) | ((u32)gb >> 28)) | (i32)gb; }
static i32 rot_or2(void)   { return (i32)(((u32)gg << 30) | ((u32)gg >> 2)) | gg; }
static i32 rot_xor(void)   { return gb ^ (i32)((u32)(i32)((u32)gg + (u32)gb) << 5); }
static i32 rot_sub(void)   { return (i32)((u32)(i32)(gb <= ga) - (u32)(i32)((u32)gb << 2)) - (i32)(((u32)gb << 30) | ((u32)gb >> 2)); }

static i32 xor_bool(void)  { return (i32)(((u32)ga << 14) | ((u32)ga >> 18)) ^ (i32)(gd > gc); }
static i32 xor_bool2(void)
{
    i32 l0 = ~(gf ? gf : 4096L);
    return (i32)(-(u32)((l0 & l0) ^ (i32)(-127L >= l0)));
}
static i32 xor_bool3(i32 x, u8 k) { i32 y = x + k; return y ^ (i32)(k > 3); }

static u16 mul_one(void)   { u8 l0 = 1; return (u16)(ge * (u16)((u8)(l0 - l0) != l0)); }
static u16 mul_zero(void)  { u8 l0 = 1; return (u16)(ge * (u16)((u8)(l0 - l0) == l0)); }
static u8  mul_one8(u8 x)  { u8 l0 = 1; return (u8)(x * (u8)((u8)(l0 - l0) != l0)); }

volatile u8  gh = 1;
volatile i16 gi = -256;
volatile i16 gj = 129;
volatile i16 gk = 200;
volatile u32 gl = 1;
volatile u8  gm = 232;

static i8 odd_frame(u32 p0, u32 p1, i16 p2)
{
    i8 l0 = (i8)(~((i8)p1));
    if ((i16)(129 > gh))
        p2 = (i16)((i16)((u16)gk * (u16)(i16)(-1)) & (i16)(gj >> (gh & 15)));
    return (i8)((u8)(i8)((i16)((u16)gj * (u16)gi) <= p2) + (u8)(i8)((u8)(i8)(l0 & l0) - (u8)(i8)(l0 / (i8)25)));
}

static u16 add_top(void)   { u16 l0 = 4096; return (u16)(-(u16)(l0 + (u16)(l0 >> (gm & 15)))); }
static u16 add_top2(void)  { u16 l0 = 0x2345; return (u16)(0x1100 + (u16)(l0 >> (gm & 7))); }

static u16 rot_mul(u8 p0, u8 p1, u16 p2)
{
    u16 l0 = (u16)(p2 >> 5);
    return (u16)((u16)((u16)(l0 << 12) | (u16)(l0 >> 4)) * p2);
}
static u16 shr_known(u16 x) { u16 l0 = (u16)(x >> 5); return (u16)(l0 >> 4); }

void diff_run(void)
{
    EMIT_I32("rot_or",   rot_or());
    EMIT_I32("rot_or2",  rot_or2());
    EMIT_I32("rot_xor",  rot_xor());
    EMIT_I32("rot_sub",  rot_sub());
    EMIT_I32("xor_bool", xor_bool());
    EMIT_I32("xor_bool2", xor_bool2());
    EMIT_I32("xor_bool3", xor_bool3(gb, (u8)gd));
    EMIT_U16("mul_one",  mul_one());
    EMIT_U16("mul_zero", mul_zero());
    EMIT_U8("mul_one8",  mul_one8((u8)gg));
    EMIT_I8("odd_frame", odd_frame(gl, gl, gi));
    EMIT_U16("add_top",  add_top());
    EMIT_U16("add_top2", add_top2());
    EMIT_U16("rot_mul",  rot_mul(gh, gh, 65535u));
    EMIT_U16("rot_mul2", rot_mul(gh, gh, gg));
    EMIT_U16("shr_known", shr_known(gg));
}
