/*
 * cf_bench: count the instructions the stretch engine needs on a ColdFire.
 *
 * Built for the MCF54415 (-mcpu=54415, the Model:Samples CPU) with no libc,
 * run under qemu-m68k -cpu cfv4e, and every executed instruction is counted
 * by cf_count.py, which also splits the count at each blk_mark() call to
 * find the most expensive 32-frame block. Setup and file loading are outside
 * the marks, so they aren't counted.
 *
 * Compile-time settings: -DRAW=\"path.raw\" (mono s16le), -DALGO=0|1|2,
 * -DTEMPO_X10, -DLEN16, -DFRAMES, -DCYC, -DSEARCH, -DDECIM, -DMATCH, -DPITCH_Q16.
 * MIT License.
 */
#include "../src/stretch.c"

#ifndef FRAMES
#define FRAMES 24000
#endif
#ifndef PITCH_Q16
#define PITCH_Q16 65536
#endif
#define MAXF (4 * 1024 * 1024)

static int16_t pcm[MAXF];
static int16_t out[64];

static long sys3(long n, long a, long b, long c)
{
    register long d0 __asm__("d0") = n;
    register long d1 __asm__("d1") = a;
    register long d2 __asm__("d2") = b;
    register long d3 __asm__("d3") = c;
    __asm__ volatile("trap #0" : "+d"(d0) : "d"(d1), "d"(d2), "d"(d3) : "memory");
    return d0;
}

/* Minimal libc bits gcc may call. */
void *memset(void *d, int c, unsigned long n) { unsigned char *p = d; while (n--) *p++ = (unsigned char)c; return d; }
void *memcpy(void *d, const void *s, unsigned long n) { unsigned char *p = d; const unsigned char *q = s; while (n--) *p++ = *q++; return d; }

/* 64-bit helpers in plain C, so every instruction is ColdFire code (the
 * cross-compiler's libgcc is built for the 68020). A firmware build would
 * link equivalents; they run once per hop/cycle, not per frame. */
typedef unsigned long long u64;
static u64 mul32(uint32_t a, uint32_t b)
{
    uint32_t a0 = a & 0xFFFF, a1 = a >> 16, b0 = b & 0xFFFF, b1 = b >> 16;
    uint32_t p00 = a0 * b0, p01 = a0 * b1, p10 = a1 * b0, p11 = a1 * b1;
    uint32_t mid = (p00 >> 16) + (p01 & 0xFFFF) + (p10 & 0xFFFF);
    uint32_t lo = (p00 & 0xFFFF) | (mid << 16);
    uint32_t hi = p11 + (p01 >> 16) + (p10 >> 16) + (mid >> 16);
    return ((u64)hi << 32) | lo;
}
u64 __muldi3(u64 a, u64 b)
{
    u64 r = mul32((uint32_t)a, (uint32_t)b);
    uint32_t hi = (uint32_t)(r >> 32) + (uint32_t)a * (uint32_t)(b >> 32) + (uint32_t)(a >> 32) * (uint32_t)b;
    return ((u64)hi << 32) | (uint32_t)r;
}
static u64 udivmod(u64 n, u64 d, u64 *rem)
{
    u64 q = 0, r = 0;
    for (int i = 63; i >= 0; i--) {
        r = (r << 1) | ((n >> i) & 1);
        if (r >= d) { r -= d; q |= (u64)1 << i; }
    }
    if (rem) *rem = r;
    return q;
}
u64 __udivdi3(u64 n, u64 d) { return udivmod(n, d, 0); }
u64 __umoddi3(u64 n, u64 d) { u64 r; udivmod(n, d, &r); return r; }

/* Called between blocks; cf_count.py counts the instructions between calls. */
__attribute__((noinline)) void blk_mark(void) { __asm__ volatile(""); }

void _start(void)
{
    long fd = sys3(5 /* open */, (long)RAW, 0, 0);
    long got = 0, r;
    if (fd < 0) sys3(1, 2, 0, 0);
    while ((r = sys3(3 /* read */, fd, (long)((char *)pcm + got), 1 << 20)) > 0) got += r;
    st_src_t s = { pcm, (uint32_t)(got / 2), 1 };
    static st_voice_t v;
    st_defaults(&v, ALGO);
#ifdef CYC
    v.cyc = CYC;
#endif
#ifdef SEARCH
    v.search = SEARCH;
#endif
#ifdef DECIM
    v.decim = DECIM;
#endif
#ifdef MATCH
    v.match = MATCH;
#endif
    v.pitch_q16 = PITCH_Q16;
    st_trig(&v, &s, LEN16);
    uint32_t dseq = st_dseq_q32(TEMPO_X10, 48000);
    volatile int16_t sink = 0;
    blk_mark();
    for (uint32_t k = 0; k < FRAMES; k += 32) {
        st_render(&v, &s, out, 32, dseq);
        sink = out[7];
        blk_mark();
    }
    (void)sink;
    sys3(1 /* exit */, 0, 0, 0);
    for (;;) {}
}
