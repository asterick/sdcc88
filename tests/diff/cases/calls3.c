/* calls3 - several literal char arguments passed on the stack. */
#include "harness.h"

static i16 seven(i8 a, i8 b, i8 c, i8 d, i8 e, i8 f, i8 g)
{
    return (i16)(a + 2 * b + 3 * c + 4 * d + 5 * e + 6 * f + 7 * g);
}
static i16 mixed(i16 x, i8 a, i8 b, i8 c, i8 d, i8 e, i16 y, i8 f)
{
    return (i16)(x - a + b * c - d + e * 3 + y - f);
}
static i16 (*volatile fp)(i8, i8, i8, i8, i8, i8, i8) = seven;
volatile i8 v = 9;

void diff_run(void)
{
    EMIT_I16("lit", seven(1, 2, 3, 4, 5, 6, 7));
    EMIT_I16("neg", seven(-1, -2, -3, -4, -5, -6, -7));
    EMIT_I16("part", seven(v, 2, v, 4, 5, v, 7));
    EMIT_I16("mixed", mixed(1000, 1, 2, 3, 4, 5, -300, 6));
    EMIT_I16("ptr", fp(7, 6, 5, 4, 3, 2, 1));
    EMIT_I16("odd", seven(1, 1, 1, 1, 100, -100, 50));
}
