/* bigret — calls returning a value through a hidden buffer (long long,
 * struct) whose register arguments occupy BA, HL and IY, so no register
 * pair is free to build the buffer address.  Differential vs host.
 */
#include "harness.h"

struct pair { i16 a; i16 b; i16 c; };

volatile i16 v1 = 1234, v2 = -77, v3 = 9;

static i64 ll3(i16 a, i16 b, i16 c)         { return (i64)a * 1000 + b - c; }
static i64 ll3p(const u8 *p, u8 **e, i16 n) { if (e) *e = (u8 *)p + n; return (i64)p[0] + n; }
static struct pair st3(i16 a, i16 b, i16 c) { struct pair r; r.a = (i16)(a + 1); r.b = (i16)(b + 2); r.c = (i16)(c + 3); return r; }

static i64 wrap(i16 a, i16 b, i16 c)
{
    i64 r = ll3(a, b, c);
    return r + a - b + c;
}

static i32 wrap_p(const u8 *p, u8 **e, i16 n)
{
    i64 r = ll3p(p, e, n);
    if (e && *e != p + n)
        return -1;
    return (i32)r + n;
}

static i16 wrap_st(i16 a, i16 b, i16 c)
{
    struct pair r = st3(a, b, c);
    return (i16)(r.a + r.b + r.c + a - b + c);
}

void diff_run(void)
{
    static const u8 buf[4] = { 40, 41, 42, 43 };
    u8 *end = 0;

    EMIT_I64("ll3",   ll3(v1, v2, v3));
    EMIT_I64("wrap",  wrap(v1, v2, v3));
    EMIT_I64("wrap2", wrap(-5, 6, -7));
    EMIT_I32("wrapp", wrap_p(buf, &end, 3));
    EMIT_U8("end",    (u8)(end - buf));
    EMIT_I32("wrapn", wrap_p(buf + 1, 0, 2));
    EMIT_I16("st",    wrap_st(v1, v2, v3));
}
