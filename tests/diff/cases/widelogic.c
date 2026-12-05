/* widelogic — 32-bit logic mixing a rotate built from two shifts with a
 * second read of the same global, an exclusive-or whose operand is a
 * widened boolean, and multiplies by a factor that folds to 0 or 1 only
 * after the front end.  Differential vs host.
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
}
