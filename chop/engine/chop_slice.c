/* Slice table: equal or transient slicing and slice roles. Integer only.
 *
 * Transient mode keeps the slice count fixed (8, 16 or 32) and snaps each grid point
 * to the strongest attack near it, so slice n still sits on step n * steps_per_slice
 * and an unchopped pattern replays the loop. Each start is moved a little before the
 * attack, onto the quietest nearby sample, so a retrigger starts from near silence. */
#include "chop.h"

#define HOP 64              /* onset analysis hop, 1.33 ms                        */
#define PREROLL 48          /* start this many frames before the attack           */
#define ONSET_MIN 384       /* attack: 1.5 log2 units (4.5 dB) over the held peak  */
#define DECAY 64            /* held peak falls 0.25 log2 units (0.75 dB) per hop   */
#ifndef LO_KICK
#define LO_KICK 40
#endif
#ifndef HAT_DIV
#define HAT_DIV 4
#endif
#define ROLE_WIN 768        /* role analysis: 16 ms after the start vs 16 ms before */

/* log2(x) in Q8, x > 0. Mantissa is linear, max error about 0.09 (0.27 dB). */
static int32_t log2_q8(uint32_t x)
{
    int32_t n = 0;
    if (x == 0)
        return 0;
    while (x >= 0x200u) { x >>= 1; n++; }
    while (x < 0x100u) { x <<= 1; n--; }
    return ((n + 8) << 8) + (int32_t)(x & 0xFFu);
}

static uint32_t iabs(int32_t v) { return (uint32_t)(v < 0 ? -v : v); }

/* Quietest sample in [a, b], ties go to the later one (closer to the attack). */
static uint32_t quietest(const int16_t *pcm, uint32_t frames, int32_t a, int32_t b)
{
    int32_t i, best = b;
    uint32_t m = 0xFFFFFFFFu;
    if (a < 0) a = 0;
    if (b >= (int32_t)frames) b = (int32_t)frames - 1;
    for (i = a; i <= b; i++) {
        uint32_t v = iabs(pcm[i]);
        if (v <= m) { m = v; best = i; }
    }
    return (uint32_t)best;
}

/* Attack sample inside hop k: the first sample whose step reaches half the hop's
 * biggest step, searching the hop before as well. */
static int32_t attack_in_hop(const int16_t *pcm, uint32_t frames, int32_t k)
{
    int32_t a = (k - 1) * HOP, b = (k + 1) * HOP, i;
    uint32_t maxd = 0;
    if (a < 1) a = 1;
    if (b > (int32_t)frames) b = (int32_t)frames;
    for (i = a; i < b; i++) {
        uint32_t d = iabs(pcm[i] - pcm[i - 1]);
        if (d > maxd) maxd = d;
    }
    for (i = a; i < b; i++)
        if (iabs(pcm[i] - pcm[i - 1]) * 2 >= maxd)
            return i;
    return k * HOP;
}

/* Band energies (low < 150 Hz, mid, high > 2 kHz) of what a slice adds: the 16 ms
 * after its start minus the 16 ms before, so the tail of the previous hit doesn't
 * count. Slices that add little are OTHER (ghosts, tails, quiet hats). */
static void classify(chop_table_t *t, const int16_t *pcm, const uint8_t *hit)
{
    uint32_t lo[CHOP_MAX_SLICES], mi[CHOP_MAX_SLICES], hi[CHOP_MAX_SLICES], maxtot = 0;
    uint8_t s;
    for (s = 0; s < t->count; s++) {
        int32_t a = (int32_t)t->start[s] - 3 * ROLE_WIN, n;
        int32_t y150 = 0, y2k = 0; /* one-pole low-passes, Q8 */
        uint32_t b[3] = { 0, 0, 0 }, f[3] = { 0, 0, 0 };
        for (n = a; n < (int32_t)t->start[s] + ROLE_WIN; n++) {
            int32_t i = n, x, l, m, h;
            while (i < 0) i += (int32_t)t->frames;
            while (i >= (int32_t)t->frames) i -= (int32_t)t->frames;
            x = pcm[i];
            /* a = 1 - exp(-2 pi fc / 48000) in Q15: 150 Hz = 636, 2 kHz = 7545 */
            y150 += ((((x << 8) - y150) >> 7) * 636) >> 8;
            y2k += ((((x << 8) - y2k) >> 7) * 7545) >> 8;
            l = y150 >> 8;
            m = (y2k >> 8) - l;
            h = x - (y2k >> 8);
            l >>= 6; m >>= 6; h >>= 6;
            if (n >= (int32_t)t->start[s]) {
                f[0] += (uint32_t)(l * l); f[1] += (uint32_t)(m * m); f[2] += (uint32_t)(h * h);
            } else if (n >= (int32_t)t->start[s] - ROLE_WIN) {
                b[0] += (uint32_t)(l * l); b[1] += (uint32_t)(m * m); b[2] += (uint32_t)(h * h);
            }
        }
        lo[s] = f[0] > b[0] ? f[0] - b[0] : 0;
        mi[s] = f[1] > b[1] ? f[1] - b[1] : 0;
        hi[s] = f[2] > b[2] ? f[2] - b[2] : 0;
        {
            uint32_t tot = lo[s] + mi[s] + hi[s];
            int32_t lv = log2_q8(f[0] + f[1] + f[2] + 1) >> 5; /* 32 = 3 dB */
            t->level[s] = (uint8_t)(lv > 255 ? 255 : lv);
            if (tot > maxtot) maxtot = tot;
        }
    }
    for (s = 0; s < t->count; s++) {
        uint32_t tot = lo[s] + mi[s] + hi[s], unit = tot / 100 + 1;
        uint32_t lo_pct = lo[s] / unit, hi_pct = hi[s] / unit;
        if (!hit[s] || tot < maxtot / 16)            /* adds less than -12 dB */
            t->role[s] = CHOP_ROLE_OTHER;
        else if (lo_pct >= LO_KICK)
            t->role[s] = CHOP_ROLE_KICK;
        else if (hi_pct >= 85 || tot < maxtot / HAT_DIV)   /* bright or quiet */
            t->role[s] = CHOP_ROLE_HAT;
        else
            t->role[s] = CHOP_ROLE_SNARE;
    }
}

uint16_t chop_steps_per_slice(const chop_table_t *t)
{
    uint16_t L = t->count ? (uint16_t)(t->steps / t->count) : 0;
    return L ? L : 1; /* callers divide by it */
}

void chop_table_build(chop_table_t *t, const int16_t *pcm, uint32_t frames,
                      uint16_t steps, uint8_t count, uint8_t detect)
{
    int32_t best_o[CHOP_MAX_SLICES + 1];
    int32_t best_k[CHOP_MAX_SLICES + 1];
    uint8_t hit[CHOP_MAX_SLICES];
    uint32_t spacing, w, i;

    if (count > CHOP_MAX_SLICES) count = CHOP_MAX_SLICES;
    while (count > 1 && count > steps) count >>= 1; /* a slice is at least one step */
    /* very short samples: each slice keeps at least two analysis hops, so starts stay
     * inside the sample and slice lengths never go negative */
    while (count > 1 && frames / count < 2 * HOP) count >>= 1;
    if (count < 1) count = 1;
    t->frames = frames;
    t->steps = steps;
    t->count = count;
    t->detect = detect;
    spacing = frames / count;
    w = spacing / 4;

    for (i = 0; i <= count; i++) { best_o[i] = 0; best_k[i] = -1; }

    if (frames < 2 * HOP) {
        /* empty or tiny sample: one slice, nothing to analyse (the wrap loops in
         * classify() would never end on frames == 0) */
        t->start[0] = 0;
        t->start[1] = frames;
        t->role[0] = CHOP_ROLE_OTHER;
        t->level[0] = 0;
        return;
    }

    if (detect == CHOP_DETECT_TRANSIENT) {
        /* One pass over the sample: log energy of the first difference per hop
         * (high frequencies, so a kick's body or a room tail doesn't hide the next
         * hit), attack strength = rise over a slowly falling held peak, strongest
         * attack in the window around each grid point. */
        int32_t env = 0;
        uint32_t k, nh = frames / HOP;
        for (k = 0; k < nh; k++) {
            uint32_t e = 0, n, pos, g, gi;
            int32_t l, o;
            for (n = k * HOP; n < (k + 1) * HOP; n++) {
                int32_t d = (pcm[n] - (n ? pcm[n - 1] : pcm[frames - 1])) >> 4;
                e += (uint32_t)(d * d) >> 2;
            }
            l = log2_q8(e + 64); /* +64: floor around -66 dBFS */
            o = l - env;
            env = l > env - DECAY ? l : env - DECAY;
            if (k < 1 || o < ONSET_MIN)
                continue;
            pos = k * HOP + HOP / 2;
            gi = (pos * count + frames / 2) / frames;
            if (gi == 0 || gi >= count)
                continue;
            g = gi * frames / count;
            if ((pos > g ? pos - g : g - pos) >= w)
                continue;
            if (o > best_o[gi]) { best_o[gi] = o; best_k[gi] = (int32_t)k; }
        }
    }

    hit[0] = 1;
    t->start[0] = 0; /* the loop starts on its downbeat */
    for (i = 1; i < count; i++) {
        int32_t g = (int32_t)(i * frames / count), s;
        hit[i] = (uint8_t)(detect != CHOP_DETECT_TRANSIENT || best_k[i] >= 0);
        if (best_k[i] >= 0) {
            int32_t a = attack_in_hop(pcm, frames, best_k[i]);
            s = (int32_t)quietest(pcm, frames, a - 2 * PREROLL, a - PREROLL);
        } else {
            s = (int32_t)quietest(pcm, frames, g - PREROLL / 2, g + PREROLL / 2);
        }
        if (s < (int32_t)t->start[i - 1] + HOP)
            s = (int32_t)t->start[i - 1] + HOP;
        t->start[i] = (uint32_t)s;
    }
    t->start[count] = frames;
    classify(t, pcm, hit);
}

void chop_pattern_straight(const chop_table_t *t, chop_step_t *pat, uint16_t len)
{
    uint16_t L = chop_steps_per_slice(t), s;
    for (s = 0; s < len; s++) {
        pat[s].trig = (uint8_t)(s % L == 0);
        pat[s].slice = (uint8_t)((s / L) % t->count);
        pat[s].flags = 0;
        pat[s].ratchet = 1;
        pat[s].move = CHOP_MOVE_NONE;
    }
}
