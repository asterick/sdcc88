/* nibble — in-place nibble shifts/rotates of memory operands, signed 8-bit
 * division by negative constants, shifts by 7, word increments by 0x100,
 * long compares against literals with repeated bytes, and masks whose
 * literal has runs of 0x00 / 0xff bytes.  Differential vs host.
 */
#include "harness.h"

volatile u16 g16 = 0xA5C3;
volatile u8  g8  = 0x9E;
volatile i8  gs8 = -100;
volatile u32 g32 = 0x55123456UL;
volatile i16 gi16 = -12345;
u16 m16; u8 m8; u32 m32; i16 mi16;

static void shr4_mem(void)  { m16 >>= 4; }
static void shr5_mem(void)  { m16 >>= 5; }
static void shl4_mem8(void) { m8 <<= 4; }
static void shr4_mem8(void) { m8 >>= 4; }
static void rot4_mem8(void) { m8 = (u8)((m8 << 4) | (m8 >> 4)); }
static void sar4_mem(void)  { mi16 >>= 4; }

static i8 div_m3(i8 x)  { return x / -3; }
static i8 mod_m3(i8 x)  { return x % -3; }
static i8 div_m7(i8 x)  { return x / -7; }
static i8 div_p3(i8 x)  { return x / 3; }
static i8 mod_p5(i8 x)  { return x % 5; }
static i8 div_var(i8 x, i8 y) { return x / y; }

static u16 shl7(u16 a, u16 b)            { m16 = a; return b << 7; }
static u16 shl7b(u8 *p, u16 b)           { b <<= 7; *p = 3; return b; }
static u16 shl7c(u16 a, u16 b, u16 c)    { m16 = (u16)(a + c); return (u16)(b << 7) ^ a; }
static u16 shr7(u16 a, u16 b)            { m16 = a; return b >> 7; }

static u16 inc256(u16 a, u16 b, u16 x)   { m16 = (u16)(a ^ b); return x + 0x100; }
static u16 inc256b(u8 *p, u16 x)         { *p = 1; return x + 0x100; }
static u16 inc256c(u16 x, u8 lo)         { u16 y = (u16)((x & 0xff00) | lo); return y + 0x100; }
static i16 dec256(i16 x, i16 y)          { mi16 = y; return x - 0x100; }

static u8 lt_a(void) { return 0x55123455UL < g32; }
static u8 lt_b(void) { return 0x56123456UL < g32; }
static u8 lt_c(void) { return 0x55005555UL < g32; }
static u8 lt_d(u32 x) { return 0x12345612UL < x; }
static u8 ge_e(u32 x) { return x >= 0x34125634UL; }

static u32 and_run(u32 x, u8 k)  { u32 y = x + k; return y & 0x0000FF37UL; }
static u32 and_run2(u32 x, u8 k) { u32 y = x ^ k; return y & 0x00FFFF0FUL; }
static u32 and_run3(u32 x)       { return (x >> 8) & 0x000000F0UL; }
static u32 or_run(u32 x, u8 k)   { u32 y = x + k; return y | 0xFFFF0041UL; }
static u32 or_run2(u32 x)        { return (x << 8) | 0x00FFFF01UL; }

void diff_run(void)
{
    u8 i;
    m16 = g16; shr4_mem(); EMIT_U16("shr4", m16);
    m16 = g16; shr5_mem(); EMIT_U16("shr5", m16);
    m8 = g8;  shl4_mem8(); EMIT_U8("shl4b", m8);
    m8 = g8;  shr4_mem8(); EMIT_U8("shr4b", m8);
    m8 = g8;  rot4_mem8(); EMIT_U8("rot4b", m8);
    mi16 = gi16; sar4_mem(); EMIT_I16("sar4", mi16);

    for (i = 0; i < 6; i++) {
        i8 x = (i8)(gs8 + i * 41);
        EMIT_I8("dm3", div_m3(x));
        EMIT_I8("mm3", mod_m3(x));
        EMIT_I8("dm7", div_m7(x));
        EMIT_I8("dp3", div_p3(x));
        EMIT_I8("mp5", mod_p5(x));
        EMIT_I8("dv",  div_var(x, (i8)(i - 3 ? i - 3 : 9)));
    }
    EMIT_I8("dm3n", div_m3(-128));
    EMIT_I8("dvn",  div_var(127, -128));

    EMIT_U16("shl7",  shl7(g16, 0x1234));
    EMIT_U16("shl7v", shl7(1, g16));
    EMIT_U16("shl7b", shl7b(&m8, g16));
    EMIT_U16("shl7c", shl7c(g16, 0x0F0F, 3));
    EMIT_U16("shr7",  shr7(2, g16));

    EMIT_U16("inc256",  inc256(1, 2, g16));
    EMIT_U16("inc256b", inc256b(&m8, g16));
    EMIT_U16("inc256c", inc256c(g16, g8));
    EMIT_I16("dec256",  dec256(gi16, 7));

    EMIT_U8("lt_a", lt_a());
    EMIT_U8("lt_b", lt_b());
    EMIT_U8("lt_c", lt_c());
    EMIT_U8("lt_d", lt_d(g32));
    EMIT_U8("lt_d2", lt_d(0x12345613UL));
    EMIT_U8("ge_e", ge_e(g32));
    EMIT_U8("ge_e2", ge_e(0x34125633UL));

    EMIT_U32("and_run",  and_run(g32, g8));
    EMIT_U32("and_run2", and_run2(g32, g8));
    EMIT_U32("and_run3", and_run3(g32));
    EMIT_U32("or_run",   or_run(g32, g8));
    EMIT_U32("or_run2",  or_run2(g32));
}
