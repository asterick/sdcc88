/* calls2 — argument shapes that mix REGISTER arguments with a STACKED argument
 * between them, plus 4-byte literal stores through a literal address.
 *
 * f(long, char, int): the long takes HL:BA, the char overflows to the stack
 * (every byte register is consumed), the int goes to IY. genSend collected the
 * registers held by earlier sends by walking back over SENDs only, so the
 * intervening IPUSH stopped the scan, IY looked free, and the long's move from
 * memory used IY as its addressing scratch (`ld iy,#_g ; ld b,1(iy)`) — wiping
 * the int already sent in IY (the peephole then deleted the now-dead IY load).
 * Every f(long, char, int) call dropped its third argument (2026-10 review).
 *
 * The 4-byte literal store through a literal address (`*p = C` with p a known
 * address, or `gl = C` where gl is addressed via its symbol) staged the literal
 * through HL without saving a live HL — the size-2 path did save it.
 * Differential vs host.
 */
#include "harness.h"

volatile i32 g7 = -17;
volatile i8  g5 = 44;
volatile i16 g1 = -100;
volatile u8  gu8 = 200;
volatile i32 gl;

static u32 f8 (i32 p0, i8 p1, i16 p2)          { return (u32)p2; }
static u32 f8b(i32 p0, i8 p1, i16 p2)          { return (u32)(p0 + p1 + p2); }
static i16 f9 (i32 p0, i16 p2)                 { return p2; }
static i16 f10(i8 p1, i16 p2)                  { return p2; }
static i16 f11(i16 p0, i8 p1, i16 p2)          { return p2; }
static i16 f12(i32 p0, i8 p1, i8 p2)           { return p2; }
static i16 f13(i32 p0, i16 p1, i16 p2)         { return p2; }
static i32 f14(i32 p0, u8 p1, i16 p2, i16 p3)  { return p0 - p1 + p2 * 2 - p3; }   /* long, stacked char, IY int, stacked int */
static i16 f15(i16 a, i16 b, i16 c, i8 d, i16 e){ return a + b + c + d + e; }       /* BA HL IY, stacked char, stacked int */

static i16 lit_store(i16 x)
{
    volatile i32 *p = &gl;                     /* literal address: the symbol */
    *p = 0x12345678L;
    return x + 1;                              /* x must survive the staged store */
}
static i32 lit_store2(i16 x, i16 y)
{
    gl = -2L;
    return (i32)x * y + (i32)(gl & 0xFF);
}

void diff_run(void)
{
    EMIT_U32("f8",   f8 (g7, g5, -4095));
    EMIT_U32("f8v",  f8 (g7, g5, g1));
    EMIT_U32("f8b",  f8b(g7, g5, g1));
    EMIT_I16("f9",   f9 (g7, -4095));
    EMIT_I16("f10",  f10(g5, -4095));
    EMIT_I16("f11",  f11(g1, g5, -4095));
    EMIT_I16("f12",  f12(g7, g5, -45));
    EMIT_I16("f13",  f13(g7, g1, -4095));
    EMIT_I32("f14",  f14(g7, gu8, g1, 77));
    EMIT_I32("f14b", f14(100000L, 1, 2, 3));
    EMIT_I16("f15",  f15(1, 2, 3, g5, g1));
    EMIT_I16("lit_store", lit_store(41));
    EMIT_I32("gl",   gl);
    EMIT_I32("lit_store2", lit_store2(300, -7));
}
