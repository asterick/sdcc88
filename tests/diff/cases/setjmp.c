/* setjmp - non-local jumps: direct, from a nested call, and with value 0. */
#include "harness.h"

#ifdef DIFF_HOST
#include <setjmp.h>
#else
typedef unsigned char jmp_buf[7];
int __setjmp(jmp_buf);
#define setjmp(b) __setjmp(b)
_Noreturn void longjmp(jmp_buf, int);
#endif

static jmp_buf env;
static volatile i16 depth;

static void dive(i16 n, i16 val)
{
    volatile i16 pad[3];
    pad[0] = n;
    depth = n;
    if (n == 0)
        longjmp(env, val);
    dive(n - 1, val);
    pad[1] = pad[0];
}

static i16 run(i16 n, i16 val)
{
    volatile i16 local = 1234;
    i16 r = setjmp(env);
    if (r == 0) {
        local = 4321;
        dive(n, val);
        return -1;
    }
    return r + (local == 4321 ? 1000 : 0);
}

void diff_run(void)
{
    volatile i16 guard = 0x5AA5;
    EMIT_I16("direct", run(0, 7));
    EMIT_I16("nested", run(5, 33));
    EMIT_I16("depth", depth);
    EMIT_I16("zero", run(2, 0));
    EMIT_I16("again", run(1, -2));
    EMIT_I16("guard", guard);
}
