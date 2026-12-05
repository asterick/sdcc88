/* libc3 - heap, strto*, sort/search, div and long-long/float library helpers. */
#include "harness.h"

#ifdef DIFF_HOST
#include <stdlib.h>
#include <string.h>
#else
typedef unsigned int size_t;
void *malloc(size_t);
void *calloc(size_t, size_t);
void *realloc(void *, size_t);
void free(void *);
long strtol(const char *, char **, int);
unsigned long strtoul(const char *, char **, int);
long long strtoll(const char *, char **, int);
long long atoll(const char *);
long long llabs(long long);
void qsort(void *, size_t, size_t, int (*compar)(const void *, const void *));
void *bsearch(const void *, const void *, size_t, size_t, int (*compar)(const void *, const void *));
void *memset(void *, int, size_t);
char *strcpy(char *, const char *);
size_t strlen(const char *);
size_t strnlen(const char *, size_t);
int strcmp(const char *, const char *);
#endif

static int cmp_i16(const void *a, const void *b)
{
    i16 x = *(const i16 *)a, y = *(const i16 *)b;
    return (x > y) - (x < y);
}

volatile i32 va = 123456789L, vb = -987;
volatile i64 la = 0x123456789ABCLL, lb = -77777LL;
volatile f32 fa = 3.25f, fb = -0.5f;

void diff_run(void)
{
    u8 *p, *q, *r;
    char *end;
    i16 tab[8];
    i16 key, *hit;
    u8 i;
    u16 sum;

    p = malloc(24);
    q = malloc(8);
    EMIT_U8("malloc.ok", p != 0 && q != 0 && p != q);
    memset(p, 0x5A, 24);
    memset(q, 0xA5, 8);
    p = realloc(p, 40);
    sum = 0;
    for (i = 0; i < 24; i++) sum += p[i];
    EMIT_U16("realloc.keep", sum);
    EMIT_U8("q.intact", q[0] == 0xA5 && q[7] == 0xA5);
    free(q);
    r = calloc(4, 4);
    sum = 0;
    for (i = 0; i < 16; i++) sum += r[i];
    EMIT_U16("calloc.zero", sum);
    free(r);
    free(p);
    p = malloc(100);
    EMIT_U8("reuse.ok", p != 0);
    free(p);

    EMIT_I32("strtol.dec", strtol("  -12345xyz", &end, 10));
    EMIT_U8("strtol.end", *end);
    EMIT_I32("strtol.hex", strtol("0x7fff", 0, 0));
    EMIT_I32("strtol.oct", strtol("0755", 0, 0));
    EMIT_U32("strtoul.b36", strtoul("zz", 0, 36));
    EMIT_I64("strtoll", strtoll("123456789012", 0, 10));
    EMIT_I64("atoll", atoll("9000000000"));
    EMIT_I64("llabs", llabs(lb));

    tab[0] = 300; tab[1] = -5; tab[2] = 77; tab[3] = 0;
    tab[4] = -3000; tab[5] = 12; tab[6] = 77; tab[7] = 1;
    qsort(tab, 8, sizeof tab[0], cmp_i16);
    for (i = 0; i < 8; i++) EMIT_I16("qsort", tab[i]);
    key = 12;
    hit = bsearch(&key, tab, 8, sizeof tab[0], cmp_i16);
    EMIT_I16("bsearch.hit", hit ? (i16)(hit - tab) : -1);
    key = 13;
    hit = bsearch(&key, tab, 8, sizeof tab[0], cmp_i16);
    EMIT_I16("bsearch.miss", hit ? (i16)(hit - tab) : -1);

    EMIT_I32("ldiv", va / vb);
    EMIT_I32("lmod", va % vb);
    EMIT_I64("llmul", la * lb);
    EMIT_I64("lldiv", la / lb);
    EMIT_I64("llmod", la % lb);
    EMIT_I64("llshr", la >> 9);
    EMIT_F32("fadd", fa + fb);
    EMIT_F32("fmul", fa * fb);
    EMIT_F32("fdiv", fa / fb);
    EMIT_I32("f2l", (i32)(fa * 1000.0f));
    EMIT_F32("l2f", (f32)va);
    EMIT_U8("flt", fa < fb);
    EMIT_U16("strnlen", strnlen("hello", 3) + strlen("hello"));
}
