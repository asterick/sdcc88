/* farobj - __far objects accessed by name: scalars of every width, read,
 * written and updated in place, alone and mixed with near operands. */
#include "harness.h"

static const volatile u8  __far c8  = 0xA5u;
static const volatile i16 __far c16 = -12345;
static const volatile u32 __far c32 = 0x89ABCDEFul;
static const volatile u64 __far c64 = 0x0123456789ABCDEFull;
static const volatile f32 __far cf  = 2.5f;
const volatile i16 __far cg = 4242;

static u8  __far w8;
static i16 __far w16;
static u32 __far w32;
static i16 __far winit = 77;

volatile i16 near_v = 100;
static i16 near_s = 7;

static i16 mix(i16 a) { return (i16)(c16 + a + near_s + cg); }
static u8 cond(void) { if (c8) return 1; return 0; }
static u8 sw(void)
{
    switch (c8 & 3) {
    case 0: return 10;
    case 1: return 11;
    case 2: return 12;
    default: return 13;
    }
}

void diff_run(void)
{
    EMIT_U8("c8", c8);
    EMIT_I16("c16", c16);
    EMIT_U32("c32", c32);
    EMIT_U64("c64", c64);
    EMIT_F32("cf", cf);
    EMIT_I16("cg", cg);
    EMIT_I16("mix", mix(near_v));
    EMIT_U8("cond", cond());
    EMIT_U8("sw", sw());
    EMIT_U8("cast", (u8)c32);
    EMIT_I32("widen", (i32)c16 * 3);

    w8 = (u8)near_v;
    w16 = c16;
    w32 = c32 ^ 0xFFFFul;
    EMIT_U8("w8", w8);
    EMIT_I16("w16", w16);
    EMIT_U32("w32", w32);
    w8 += 3;
    w16 -= near_s;
    w32 <<= 4;
    w16++;
    EMIT_U8("w8.rmw", w8);
    EMIT_I16("w16.rmw", w16);
    EMIT_U32("w32.rmw", w32);
    EMIT_I16("winit", winit);
    winit = (i16)(winit + w16);
    EMIT_I16("winit.rmw", winit);
}
