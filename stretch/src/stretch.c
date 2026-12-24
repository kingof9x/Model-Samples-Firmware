/* stretch.c: see stretch.h. MIT License. */
#include "stretch.h"

#define W_ONE (1 << 24)

/* ---- sample access ------------------------------------------------------ */

static inline int32_t rd(const st_src_t *s, const st_cur_t *c)
{
    uint32_t i = c->i;
    if (i >= s->len) return 0;                 /* one-shot, past the end */
    int32_t a = s->pcm[i];
    if (!c->f) return a;
    uint32_t i1 = i + 1;
    if (i1 >= s->len) i1 = s->loop ? 0 : i;
    int32_t b = s->pcm[i1];
    return a + (((b - a) * (int32_t)(c->f >> 2)) >> 14);
}

static inline void adv(const st_src_t *s, st_cur_t *c, uint32_t pi, uint32_t pf)
{
    c->f += pf;
    c->i += pi + (c->f >> 16);
    c->f &= 0xFFFF;
    if (s->loop && c->i >= s->len) c->i -= s->len;
}

static inline int16_t sat16(int32_t x)
{
    return (int16_t)(x > 32767 ? 32767 : x < -32768 ? -32768 : x);
}

/* Where the loop should be now: sequencer position -> source frame.
 * Returns 0 and sets *ti, or returns 1 if a one-shot has run out. */
static int target(const st_voice_t *v, const st_src_t *s, uint64_t seq_q32, uint32_t *ti)
{
    uint64_t t = ((seq_q32 >> 16) * (uint64_t)v->fps16_q16 + 0x80000000u) >> 32;  /* frames, rounded */
    if (t >= s->len) {
        if (!s->loop) return 1;
        while (t >= s->len) t -= s->len;   /* no 64-bit divide on the device */
    }
    *ti = (uint32_t)t;
    return 0;
}

/* ---- public setup ------------------------------------------------------- */

void st_defaults(st_voice_t *v, int algo)
{
    v->algo = (uint8_t)algo;
    v->pitch_q16 = 65536;
    v->xfade = 0;
    v->search = 0; v->match = 0; v->decim = 1;
    if (algo == ST_AKAI) {
        v->cyc = 1200;           /* 25 ms: a beat-friendly cycle */
    } else if (algo == ST_CLEAN) {
        v->cyc = 512;            /* hop 10.7 ms, 21 ms segments */
        v->search = 256;         /* +-5.3 ms: lines up periods down to ~94 Hz */
        v->match = 256;          /* frames compared per candidate */
        v->decim = 8;            /* every 8th frame: 32 points per candidate */
    } else {
        v->cyc = 512;
    }
}

uint32_t st_dseq_q32(uint32_t bpm_x10, uint32_t sr)
{
    /* sixteenths per frame = bpm / 60 * 4 / sr = bpm_x10 / (150 * sr) */
    return (uint32_t)(((uint64_t)bpm_x10 << 32) / ((uint64_t)150u * sr));
}

void st_trig(st_voice_t *v, const st_src_t *s, uint32_t len16)
{
    v->fps16_q16 = len16 ? (uint32_t)(((uint64_t)s->len << 16) / len16) : 0;
    v->len16 = len16;
    v->seq_q32 = 0;
    v->ph = 0;
    v->hop = v->cyc ? v->cyc : 512;
    v->cur.i = 0; v->cur.f = 0;
    v->tail = v->cur;
    v->fading = 0;
    v->w = W_ONE; v->dw = 0;
    v->done = 0;
    v->n_hops = v->n_cand = v->n_points = 0;
    v->max_dev = 0; v->sum_dev = 0;
    v->s_on = 0; v->s_k = v->s_n = 0;
    if (!len16) v->algo = ST_STD;
}

/* ---- CLEAN: WSOLA search ------------------------------------------------ */

/* Sum of |a - b| over npts points, stride `step` frames, both ranges inside
 * the sample. Stops early once it passes `limit`. The default stride (8) has
 * an unrolled path with constant offsets: about 6 instructions per point on
 * ColdFire (two mvs.w loads, sub, branch-free abs, add). */
#ifndef SAD_VARIANT
#define SAD_VARIANT 1
#endif
#if SAD_VARIANT == 0
#define ABSD(o) do { int32_t d_ = (int32_t)pa[o] - (int32_t)pb[o]; \
                     int32_t m_ = d_ >> 31; acc += (uint32_t)((d_ ^ m_) - m_); } while (0)
#else
#define ABSD(o) do { int32_t d_ = (int32_t)pa[o] - (int32_t)pb[o]; \
                     if (d_ < 0) { d_ = -d_; } \
                     acc += (uint32_t)d_; } while (0)
#endif

static uint32_t sad_fast(const int16_t *pa, const int16_t *pb, uint32_t npts,
                         uint32_t step, uint32_t limit, uint32_t *used)
{
    uint32_t acc = 0, j = 0;
    if (step == 8) {
        while (j + 8 <= npts) {
            ABSD(0); ABSD(8); ABSD(16); ABSD(24); ABSD(32); ABSD(40); ABSD(48); ABSD(56);
            pa += 64; pb += 64; j += 8;
            if (acc >= limit) { *used += j; return acc; }
        }
    }
    while (j < npts) {
        uint32_t end = j + 8 < npts ? j + 8 : npts;
        for (; j < end; j++) {
            ABSD(0);
            pa += step; pb += step;
        }
        if (acc >= limit) break;
    }
    *used += j;
    return acc;
}

/* General version: fractional stride (pitch) and wrap-around / zero past end. */
static uint32_t sad_slow(const st_src_t *s, uint32_t a, uint32_t b, uint32_t npts,
                         uint32_t step_q16, uint32_t limit, uint32_t *used)
{
    uint32_t acc = 0;
    uint64_t oa = (uint64_t)a << 16, ob = (uint64_t)b << 16;
    for (uint32_t j = 0; j < npts; j++) {
        uint32_t ia = (uint32_t)(oa >> 16), ib = (uint32_t)(ob >> 16);
        if (s->loop) { while (ia >= s->len) ia -= s->len; while (ib >= s->len) ib -= s->len; }
        int32_t xa = ia < s->len ? s->pcm[ia] : 0;
        int32_t xb = ib < s->len ? s->pcm[ib] : 0;
        int32_t d = xa - xb;
        acc += (uint32_t)(d < 0 ? -d : d);
        oa += step_q16; ob += step_q16;
        if ((j & 7) == 7 && acc >= limit) { *used += j + 1; return acc; }
    }
    *used += npts;
    return acc;
}

static uint32_t sad(st_voice_t *v, const st_src_t *s, uint32_t a, uint32_t b,
                    uint32_t npts, uint32_t span, uint32_t limit)
{
    v->n_cand++;
    if (a + span < s->len && b + span < s->len) {
        /* Pitch scales template and candidate alike, so comparing them at
         * unit rate finds the same best offset; it lets the unrolled path run. */
        return sad_fast(s->pcm + a, s->pcm + b, npts, v->decim, limit, &v->n_points);
    }
    return sad_slow(s, a, b, npts, (uint32_t)v->decim * v->pitch_q16, limit, &v->n_points);
}

/* Candidate number k of the search: 0 is the target itself, then +-D,
 * +-2D ... out to +-search (coarse pass, nearest first so ties keep timing),
 * then every frame between the coarse winner's neighbours (fine pass). */
static void search_begin(st_voice_t *v, const st_src_t *s, uint32_t tail, uint32_t tgt)
{
    uint32_t D = v->decim ? v->decim : 1;
    v->s_tail = tail;
    v->s_tgt = tgt;
    v->s_k = 0;
    v->s_best = 0xFFFFFFFFu;
    v->s_bestc = (int32_t)tgt;
    v->s_c0 = (int32_t)tgt;
    v->s_n = v->search ? 1 + 2 * (v->search / D) + 2 * (D - 1) : 0;
    v->s_on = v->s_n != 0 && s->len != 0;
}

static void search_run(st_voice_t *v, const st_src_t *s, uint32_t upto)
{
    if (!v->s_on) return;
    const uint32_t D = v->decim ? v->decim : 1;
    const uint32_t L = v->match ? v->match : v->hop;
    const uint32_t npts = L / D;
    /* sad_fast() reads L frames at unit rate whatever the pitch, so below
     * original pitch the bounds check must still cover L frames. */
    const uint32_t lp = (uint32_t)(((uint64_t)L * v->pitch_q16) >> 16);
    const uint32_t span = (lp > L ? lp : L) + 1;
    const uint32_t ncoarse = 1 + 2 * (v->search / D);
    const int32_t tgt = (int32_t)v->s_tgt;
    if (upto > v->s_n) upto = v->s_n;
    if (!npts) { v->s_k = v->s_n; return; }

    while (v->s_k < upto) {
        uint32_t k = v->s_k++;
        int32_t c;
        if (k < ncoarse) {
            int32_t off = (int32_t)((k + 1) / 2 * D);
            c = (k & 1) ? tgt + off : tgt - off;
        } else {
            if (k == ncoarse) v->s_c0 = v->s_bestc;      /* coarse winner */
            uint32_t j = k - ncoarse;                    /* 0 .. 2(D-1)-1 */
            int32_t off = (int32_t)(j / 2 + 1);
            c = v->s_c0 + ((j & 1) ? off : -off);
        }
        uint32_t uc;
        if (c < 0 || (uint32_t)c >= s->len) {
            if (!s->loop) continue;
            /* The search can be wider than the whole sample (a short looped
             * one-shot or a single cycle): wrap with a real modulo. Adding or
             * subtracting len once left c negative, so uc became ~4e9 and
             * sad_slow() spent millions of steps per point wrapping it back. */
            c %= (int32_t)s->len;
            if (c < 0) c += (int32_t)s->len;
        }
        uc = (uint32_t)c;
        uint32_t d = sad(v, s, v->s_tail, uc, npts, span, v->s_best);
        if (d < v->s_best) { v->s_best = d; v->s_bestc = (int32_t)uc; }
    }
}

/* Where a cursor will be after `frames` frames (no reads). */
static uint32_t ahead(const st_voice_t *v, const st_src_t *s, st_cur_t c, uint32_t frames)
{
    uint64_t p = ((uint64_t)c.i << 16) + c.f + (uint64_t)frames * v->pitch_q16;
    uint64_t i = p >> 16;
    if (s->loop) while (i >= s->len) i -= s->len;
    return (uint32_t)i;
}

/* ---- render ------------------------------------------------------------- */

/* Frames until the sequencer reaches the end of the loop (the next multiple
 * of Len), or 0xFFFFFFFF if that is further than `within` frames away. */
static uint32_t frames_to_end(const st_voice_t *v, uint32_t dseq_q32, uint32_t within)
{
    const uint64_t period = (uint64_t)v->len16 << 32;
    uint64_t into = v->seq_q32;
    if (!period || !dseq_q32) return 0xFFFFFFFFu;
    while (into >= period) into -= period;
    uint64_t rem = period - into;
    if (rem > (uint64_t)dseq_q32 * within) return 0xFFFFFFFFu;
    /* rem < 2^33 here; drop 4 bits so the divide is 32-bit (error < 1 frame). */
    uint32_t r = (uint32_t)(rem >> 4), d = dseq_q32 >> 4;
    return d ? (r + d - 1) / d : 0xFFFFFFFFu;
}

/* Start of a cycle (AKAI) or hop (CLEAN), at sequencer position v->seq_q32. */
static void seg_start(st_voice_t *v, const st_src_t *s, uint32_t dseq_q32)
{
    uint32_t ti;
    v->hop = v->cyc ? v->cyc : 512;
    v->ph = v->hop;
    v->n_hops++;
    if (v->done || target(v, s, v->seq_q32, &ti)) {
        v->done = 1;
        v->fading = 0;
        v->s_on = 0;
        return;
    }
    /* End alignment: when the loop's end is near, size the last segment so
     * it ends exactly where the sequencer reaches the end of Len, and start
     * it so the read head reaches the file's last frame at that moment. The
     * next pass (re-trig or LOOP wrap) then continues from frame 0 without a
     * step, so the seam is as clean as the file's own. The segment before it
     * is shortened if needed so the last one is 0.5..1.5 hops long. */
    int at_end = 0;
    {
        uint32_t seg = v->hop;
        uint32_t fe = frames_to_end(v, dseq_q32, 2 * seg);
        if (fe >= 1 && fe <= seg + seg / 2) {
            uint32_t back = (uint32_t)(((uint64_t)fe * v->pitch_q16) >> 16);
            if (back <= s->len) {
                ti = s->len - back;
                if (ti >= s->len) ti -= s->len;
                at_end = 1;
                v->hop = v->ph = fe;
            }
        } else if (fe != 0xFFFFFFFFu && fe > seg + seg / 2) {
            v->hop = v->ph = fe - seg;
        }
    }
    if (v->algo == ST_CLEAN) {
        if (at_end && v->n_hops > 1) {
            v->tail = v->cur;
            v->cur.i = ti;
            v->cur.f = 0;
            v->fading = 1; v->w = 0; v->dw = W_ONE / (int32_t)v->hop;
            v->s_on = 0;
        } else if (v->n_hops == 1 || !v->s_on) {
            v->cur.i = ti; v->cur.f = 0; v->fading = 0;  /* keep the attack */
        } else {
            search_run(v, s, v->s_n);                     /* finish; normally nothing left */
            v->tail = v->cur;
            v->cur.i = (uint32_t)v->s_bestc;
            v->cur.f = v->tail.f;
            v->fading = 1; v->w = 0; v->dw = W_ONE / (int32_t)v->hop;
            uint32_t d = v->cur.i > ti ? v->cur.i - ti : ti - v->cur.i;
            if (s->loop && d > s->len / 2) d = s->len - d;
            if (d > v->max_dev) v->max_dev = d;
            v->sum_dev += d;
        }
        /* Queue the search for the next hop: the template is where this
         * segment will be by then, the target is where the loop should be
         * by then at the current tempo. */
        uint32_t nt;
        if (target(v, s, v->seq_q32 + (uint64_t)dseq_q32 * v->hop, &nt))
            v->s_on = 0;
        else
            search_begin(v, s, ahead(v, s, v->cur, v->hop), nt);
    } else { /* ST_AKAI */
        if (v->xfade && v->n_hops > 1) {
            v->tail = v->cur;
            v->fading = 1; v->w = 0;
            v->dw = W_ONE / (int32_t)(v->xfade < v->hop ? v->xfade : v->hop);
        }
        v->cur.i = ti; v->cur.f = 0;
    }
}

/* Frames from i until the end of the sample (how far a plain pointer run can go). */
static inline uint32_t room(const st_src_t *s, uint32_t i)
{
    return i < s->len ? s->len - i : 0;
}

void st_render(st_voice_t *v, const st_src_t *s, int16_t *out, uint32_t n,
               uint32_t dseq_q32)
{
    const uint32_t pi = v->pitch_q16 >> 16, pf = v->pitch_q16 & 0xFFFF;
    const uint64_t seq0 = v->seq_q32;

    if (v->algo == ST_STD || !v->fps16_q16) {
        for (uint32_t k = 0; k < n; k++) {
            out[k] = sat16(rd(s, &v->cur));
            adv(s, &v->cur, pi, pf);
        }
        v->seq_q32 = seq0 + (uint64_t)dseq_q32 * n;
        return;
    }

    uint32_t k = 0;
    while (k < n) {
        if (v->ph == 0) {
            v->seq_q32 = seq0 + (uint64_t)dseq_q32 * k;
            seg_start(v, s, dseq_q32);
        }
        /* Run to the end of the segment or the block. */
        uint32_t m = n - k < v->ph ? n - k : v->ph;
        if (v->fading) {
            /* Crossfade can end before the segment does (AKAI xfade). */
            uint32_t left = (uint32_t)((W_ONE - v->w + v->dw - 1) / v->dw);
            if (left < m) m = left;
        }
        int16_t *o = out + k;
        v->ph -= m;
        k += m;
        if (v->s_on && v->algo == ST_CLEAN)   /* keep the search on pace */
            search_run(v, s, (v->s_n * (v->hop - v->ph) + v->hop - 1) / v->hop);  /* 32-bit: s_n * hop < 2^20 */

        if (v->done) {
            for (uint32_t j = 0; j < m; j++) o[j] = 0;
            continue;
        }
        if (v->pitch_q16 == 65536 && room(s, v->cur.i) >= m &&
            (!v->fading || room(s, v->tail.i) >= m)) {
            /* Fast path: original pitch, no wrap inside this run. */
            const int16_t *pb = s->pcm + v->cur.i;
            if (v->fading) {
                const int16_t *pa = s->pcm + v->tail.i;
                int32_t w = v->w, dw = v->dw;
                for (uint32_t j = 0; j < m; j++) {
                    int32_t a = pa[j];
                    o[j] = (int16_t)(a + (((pb[j] - a) * (w >> 10)) >> 14));  /* convex: no clip */
                    w += dw;
                }
                v->w = w;
                v->tail.i += m;
                if (s->loop && v->tail.i >= s->len) v->tail.i -= s->len;
                if (w >= W_ONE) v->fading = 0;
            } else {
                for (uint32_t j = 0; j < m; j++) o[j] = pb[j];
            }
            v->cur.i += m;
            if (s->loop && v->cur.i >= s->len) v->cur.i -= s->len;
            continue;
        }
        /* Last read is p[i + floor((f + (m-1) x pitch) / 65536) + 1]; with the
         * fraction f up to almost 1 that is up to floor(m x pitch) + 2, so the
         * run needs that + 1 frames of room (+2 read one past the sample). */
        uint32_t need = (uint32_t)(((uint64_t)m * v->pitch_q16) >> 16) + 3;
        if (v->pitch_q16 != 65536 && room(s, v->cur.i) >= need &&
            (!v->fading || room(s, v->tail.i) >= need)) {
            /* Pitched fast path: linear interpolation, no wrap inside this run. */
            const int16_t *p = s->pcm;
            uint32_t bi = v->cur.i, bf = v->cur.f;
            if (v->fading) {
                uint32_t ai = v->tail.i, af = v->tail.f;
                int32_t w = v->w, dw = v->dw;
                for (uint32_t j = 0; j < m; j++) {
                    int32_t a0 = p[ai], b0 = p[bi];
                    int32_t a = a0 + (((p[ai + 1] - a0) * (int32_t)(af >> 2)) >> 14);
                    int32_t b = b0 + (((p[bi + 1] - b0) * (int32_t)(bf >> 2)) >> 14);
                    o[j] = (int16_t)(a + (((b - a) * (w >> 10)) >> 14));
                    w += dw;
                    af += pf; ai += pi + (af >> 16); af &= 0xFFFF;
                    bf += pf; bi += pi + (bf >> 16); bf &= 0xFFFF;
                }
                v->w = w;
                v->tail.i = ai; v->tail.f = af;
                if (s->loop && v->tail.i >= s->len) v->tail.i -= s->len;
                if (w >= W_ONE) v->fading = 0;
            } else {
                for (uint32_t j = 0; j < m; j++) {
                    int32_t b0 = p[bi];
                    o[j] = (int16_t)(b0 + (((p[bi + 1] - b0) * (int32_t)(bf >> 2)) >> 14));
                    bf += pf; bi += pi + (bf >> 16); bf &= 0xFFFF;
                }
            }
            v->cur.i = bi; v->cur.f = bf;
            if (s->loop && v->cur.i >= s->len) v->cur.i -= s->len;
            continue;
        }
        /* General path: wrap-around inside the run, end of a one-shot. */
        for (uint32_t j = 0; j < m; j++) {
            int32_t y;
            if (v->fading) {
                int32_t a = rd(s, &v->tail), b = rd(s, &v->cur);
                y = a + (((b - a) * (v->w >> 10)) >> 14);
                adv(s, &v->tail, pi, pf);
                v->w += v->dw;
            } else {
                y = rd(s, &v->cur);
            }
            adv(s, &v->cur, pi, pf);
            o[j] = sat16(y);
        }
        if (v->fading && v->w >= W_ONE) v->fading = 0;
    }
    v->seq_q32 = seq0 + (uint64_t)dseq_q32 * n;
    /* Keep the position inside one Len. With LOOP on and a single trig it would
     * otherwise grow for as long as the note plays, and the wrap loops in
     * target() and frames_to_end() would cost more on every hop. */
    if (v->len16) {
        const uint64_t period = (uint64_t)v->len16 << 32;
        while (v->seq_q32 >= period) v->seq_q32 -= period;
    }
}
