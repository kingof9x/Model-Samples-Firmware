/* Chop moves, shared by Chop (sequenced) and Live Chop (held). Integer only.
 *
 * Chop is stateless: every decision is a hash of (seed, step), so the pattern is
 * chopped the same way on every pass, a p-lock on one step never changes another
 * step, and Commit is just "resolve every step once". */
#include "chop.h"

static uint32_t hash3(uint32_t a, uint32_t b, uint32_t c)
{
    uint32_t x = a * 0x9E3779B1u ^ (b + 0x7F4A7C15u) * 0x85EBCA77u ^ c * 0xC2B2AE3Du;
    x ^= x >> 16; x *= 0x7FEB352Du;
    x ^= x >> 15; x *= 0x846CA68Bu;
    x ^= x >> 16;
    return x;
}

/* Move weights per style: SWAP, SHUFFLE, REVERSE, STUTTER, RATCHET, HALFTIME. */
static const uint8_t weights[CHOP_STYLE_COUNT][6] = {
    /* ROLLER   */ { 45, 0, 5, 35, 15, 0 },
    /* JUNGLE   */ { 30, 10, 15, 15, 20, 10 },
    /* HALFTIME */ { 20, 0, 10, 10, 10, 50 },
    /* GLITCH   */ { 10, 15, 15, 30, 30, 0 },
    /* RANDOM   */ { 0, 60, 15, 10, 10, 5 },
};

const uint8_t chop_live_rates[8] = { 192, 96, 48, 24, 16, 12, 6, 3 };

/* Previous trig at or before step (cyclic). Returns how many steps back, len if none. */
static uint16_t last_trig(const chop_step_t *pat, uint16_t len, uint16_t step, uint16_t skip)
{
    uint16_t k;
    for (k = skip; k < len; k++) {
        uint16_t s = (uint16_t)((step + len - k) % len);
        if (pat[s].trig)
            return k;
    }
    return len;
}

/* A random slice with the same role as `slice`, or `slice` if it is the only one. */
static uint8_t same_role(const chop_table_t *t, uint8_t slice, uint32_t r)
{
    uint8_t list[CHOP_MAX_SLICES], n = 0, s;
    for (s = 0; s < t->count; s++)
        if (s != slice && t->role[s] == t->role[slice])
            list[n++] = s;
    return n ? list[r % n] : slice;
}

static uint8_t pick_role(const chop_table_t *t, uint8_t role, uint8_t fallback, uint32_t r)
{
    uint8_t list[CHOP_MAX_SLICES], n = 0, s;
    for (s = 0; s < t->count; s++)
        if (t->role[s] == role)
            list[n++] = s;
    return n ? list[r % n] : fallback;
}

void chop_resolve(const chop_table_t *t, const chop_params_t *p, const chop_step_t *pat,
                  const chop_lock_t *locks, uint16_t len, uint16_t step, uint32_t abs_bar,
                  chop_step_t *out)
{
    const chop_step_t *in = &pat[step];
    uint8_t amount = p->amount, style = p->style, sib = (uint8_t)(step % 16);
    const uint8_t *w;
    uint32_t r, sum, pick;

    *out = *in;
    if (locks && locks[step].amount != CHOP_NO_LOCK) amount = locks[step].amount;
    if (locks && locks[step].style != CHOP_NO_LOCK) style = locks[step].style;
    if (amount > 100) amount = 100;
    if (style >= CHOP_STYLE_COUNT) style = CHOP_STYLE_JUNGLE;
    if (amount == 0)
        return; /* Chop off: the pattern plays exactly as programmed */
    w = weights[style];

    /* Fill: last bar of a phrase, second half, snare roll with rising ratchets. */
    if (p->fill_every && abs_bar % p->fill_every == (uint32_t)(p->fill_every - 1) && sib >= 8) {
        uint32_t rf = hash3(p->seed, 0xF111u, step / 16u); /* same each pass */
        uint32_t chance = amount * 2u > 100u ? 100u : amount * 2u;
        if (rf % 100u < chance) {
            if (in->trig && (sib & 1u) == 0) {
                out->slice = pick_role(t, CHOP_ROLE_SNARE, in->slice, rf >> 8);
                out->flags = 0;
                out->ratchet = (uint8_t)(sib < 12 ? 2 : sib < 14 ? 3 : 4);
                out->move = CHOP_MOVE_FILL;
            }
            return;
        }
    }

    sum = (uint32_t)w[0] + w[1] + w[2] + w[3] + w[4] + w[5];

    /* Half-time beat: decided once per beat, the beat's slices play at half speed. */
    if (w[5]) {
        uint16_t bs = (uint16_t)(step - step % 4u), off = (uint16_t)(step - bs);
        uint32_t rh = hash3(p->seed, bs, 0x4A1Fu);
        if (rh % (100u * sum) < (uint32_t)amount * w[5]) {
            uint16_t src = (uint16_t)(bs + off / 2), k;
            out->move = CHOP_MOVE_HALFTIME;
            if (off & 1u) { out->trig = 0; return; }
            if (src >= len) src = (uint16_t)(src % len);
            k = last_trig(pat, len, src, 0);
            if (k >= len) { out->trig = 0; return; }
            *out = pat[(src + len - k) % len];
            out->move = CHOP_MOVE_HALFTIME;
            out->trig = 1;
            return;
        }
    }

    if (!in->trig)
        return;
    r = hash3(p->seed, step, 0x3C9Au);
    if (r % 100u >= amount)
        return;

    /* Pick a move by weight. Ratchets go on the last beat of a bar unless GLITCH. */
    {
        uint32_t ws[5], total = 0, i;
        for (i = 0; i < 5; i++) {
            ws[i] = w[i];
            if (i == 4 && sib < 12 && style != CHOP_STYLE_GLITCH) ws[i] = 0;
            total += ws[i];
        }
        if (total == 0)
            return;
        pick = (r >> 8) % total;
        for (i = 0; i < 5 && pick >= ws[i]; i++)
            pick -= ws[i];
        r >>= 16;
        switch (i + 1) {
        case CHOP_MOVE_SWAP:
            out->slice = same_role(t, in->slice, r);
            break;
        case CHOP_MOVE_SHUFFLE:
            out->slice = (uint8_t)(r % t->count);
            break;
        case CHOP_MOVE_REVERSE:
            out->flags ^= CHOP_F_REVERSE;
            break;
        case CHOP_MOVE_STUTTER: {
            uint16_t k = last_trig(pat, len, step, 1);
            if (k < len) {
                const chop_step_t *pv = &pat[(step + len - k) % len];
                out->slice = pv->slice;
                out->flags = pv->flags;
            }
            break;
        }
        default: /* RATCHET */
            out->ratchet = (uint8_t)(2 + r % 3u);
            break;
        }
        out->move = (uint8_t)(i + 1);
    }
}

void chop_commit(const chop_table_t *t, const chop_params_t *p, const chop_step_t *pat,
                 const chop_lock_t *locks, uint16_t len, chop_step_t *out)
{
    uint16_t s;
    for (s = 0; s < len; s++)
        chop_resolve(t, p, pat, locks, len, s, s / 16u, &out[s]);
}

void chop_live_press(chop_live_t *l, uint8_t move, uint8_t rate)
{
    l->held = 1;
    l->move = move < CHOP_LIVE_COUNT ? move : CHOP_LIVE_ROLL;
    l->rate = rate < 8 ? rate : 5;
}

void chop_live_release(chop_live_t *l)
{
    l->held = 0;
}

/* ------------------------------------------------------------------ sequencer glue */

typedef struct {
    const chop_table_t *t;
    const chop_params_t *p;
    const chop_step_t *pat;
    const chop_lock_t *locks;
    uint16_t len;
} seq_ctx;

static void resolve_abs(const seq_ctx *c, uint32_t abs_step, chop_step_t *out)
{
    chop_resolve(c->t, c->p, c->pat, c->locks, c->len, (uint16_t)(abs_step % c->len),
                 abs_step / 16u, out);
}

/* Steps from abs_step to the next resolved trig, and that trig. */
static uint16_t next_trig(const seq_ctx *c, uint32_t abs_step, chop_step_t *nx)
{
    uint16_t k;
    for (k = 1; k <= c->len; k++) {
        resolve_abs(c, abs_step + k, nx);
        if (nx->trig)
            return k;
    }
    nx->trig = 0;
    return c->len;
}

/* The slice sounding at abs_step and how many steps ago it was triggered. */
static uint16_t sounding(const seq_ctx *c, uint32_t abs_step, chop_step_t *ev)
{
    uint16_t k;
    for (k = 0; k < c->len && k <= abs_step; k++) {
        resolve_abs(c, abs_step - k, ev);
        if (ev->trig)
            return k;
    }
    ev->trig = 1; ev->slice = 0; ev->flags = 0; ev->ratchet = 1;
    return 0;
}

void chop_play_from_step(const chop_engine_t *e, const chop_step_t *s, uint16_t span_steps,
                         const chop_step_t *next, chop_play_t *out)
{
    const chop_table_t *t = e->t;
    out->trig = s->trig;
    out->slice = s->slice;
    out->flags = (uint8_t)(s->flags & CHOP_F_REVERSE);
    out->ratchet = s->ratchet ? s->ratchet : 1;
    out->span_q8 = span_steps * e->step_q8;
    out->period_q8 = 0;
    out->offset = 0;
    out->seq_next = (uint8_t)(e->native && out->ratchet == 1 && !(s->flags & CHOP_F_REVERSE) &&
                              next && next->trig && next->ratchet <= 1 &&
                              !(next->flags & CHOP_F_REVERSE) &&
                              next->slice == (s->slice + 1) % t->count &&
                              span_steps == chop_steps_per_slice(t));
}

static void play_slice(const chop_engine_t *e, uint8_t slice, uint8_t flags, uint16_t span,
                       chop_play_t *out)
{
    chop_step_t s;
    s.trig = 1; s.slice = slice; s.flags = flags; s.ratchet = 1; s.move = 0;
    chop_play_from_step(e, &s, span, 0, out);
}

static void live_step(chop_engine_t *e, const seq_ctx *c, chop_live_t *l, uint32_t abs_step,
                      const chop_step_t *cur, uint16_t span, const chop_step_t *nx,
                      chop_play_t *out)
{
    uint32_t k = abs_step - l->press_step;
    uint32_t rate_q8 = e->step_q8 / 12u * chop_live_rates[l->rate];
    uint16_t rate_steps = (uint16_t)(chop_live_rates[l->rate] / 12u);
    uint32_t r = hash3(l->press_step, k, 0x11CEu);
    chop_step_t snd;
    if (rate_steps == 0) rate_steps = 1;

    out->trig = 0;
    switch (l->move) {
    case CHOP_LIVE_ROLL:
        sounding(c, abs_step, &snd);
        play_slice(e, snd.slice, 0, 1, out);
        out->period_q8 = rate_q8;
        if (k) out->flags |= CHOP_P_LATCH;
        break;
    case CHOP_LIVE_STUTTER:
        if (k == 0) {
            play_slice(e, l->slice, 0, 1, out);
            out->offset = l->offset;
            out->period_q8 = rate_q8;
        }
        break;
    case CHOP_LIVE_REVERSE:
        if (cur->trig) {
            chop_play_from_step(e, cur, span, nx, out);
            out->flags |= CHOP_P_REVERSE;
            out->seq_next = 0;
        } else if (k == 0) {
            play_slice(e, l->slice, CHOP_F_REVERSE, chop_steps_per_slice(c->t), out);
        }
        break;
    case CHOP_LIVE_HALFTIME:
        if ((k & 1u) == 0) {
            chop_step_t src, n2;
            uint32_t sa = l->press_step + k / 2;
            resolve_abs(c, sa, &src);
            if (src.trig || k == 0) {
                uint16_t sp;
                if (!src.trig) sounding(c, sa, &src);
                sp = next_trig(c, sa, &n2);
                chop_play_from_step(e, &src, (uint16_t)(2 * sp), 0, out);
            }
        }
        break;
    case CHOP_LIVE_SHUFFLE:
        if (k % rate_steps == 0)
            play_slice(e, (uint8_t)(r % c->t->count), 0, rate_steps, out);
        break;
    case CHOP_LIVE_SWAP:
        if (cur->trig) {
            chop_step_t sw = *cur;
            sw.slice = same_role(c->t, cur->slice, r);
            chop_play_from_step(e, &sw, span, 0, out);
        } else if (k == 0) {
            play_slice(e, l->slice, 0, span, out);
            out->offset = l->offset;
        }
        break;
    case CHOP_LIVE_FILL:
        if (k % 4u == 0) {
            uint32_t sh = k / 4u, per = sh < 32u ? rate_q8 >> sh : 0, min = e->step_q8 / 4u;
            play_slice(e, pick_role(c->t, CHOP_ROLE_SNARE, l->slice, hash3(l->press_step, 7, 7)),
                       0, 4, out);
            out->period_q8 = per < min ? min : per;
        }
        break;
    default: { /* SCATTER: the Chop moves at full amount, new seed each press */
        chop_params_t sp;
        chop_step_t ev, n2;
        seq_ctx c2 = *c;
        uint16_t span2;
        sp.amount = 100; sp.style = CHOP_STYLE_JUNGLE; sp.fill_every = 0;
        sp.seed = (uint16_t)(l->press_step * 31u + 17u);
        c2.p = &sp; c2.locks = 0;
        resolve_abs(&c2, abs_step, &ev);
        if (ev.trig) {
            span2 = next_trig(&c2, abs_step, &n2);
            chop_play_from_step(e, &ev, span2, &n2, out);
        } else if (k == 0) {
            span2 = sounding(&c2, abs_step, &ev);
            chop_play_from_step(e, &ev, 1, 0, out);
            out->offset = (span2 * e->step_q8) >> 8;
        }
        break;
    }
    }
}

void chop_sequence_step(chop_engine_t *e, chop_engine_t *le, const chop_params_t *p,
                        const chop_step_t *pat, const chop_lock_t *locks, uint16_t len,
                        uint32_t abs_step, chop_live_t *live, chop_play_t *out,
                        chop_play_t *lout)
{
    seq_ctx c;
    chop_step_t cur, nx;
    uint16_t span;
    c.t = e->t; c.p = p; c.pat = pat; c.locks = locks; c.len = len;

    /* The pattern always runs, also while Live Chop is held, so letting go lands
     * exactly where the pattern is. */
    resolve_abs(&c, abs_step, &cur);
    span = next_trig(&c, abs_step, &nx);
    chop_play_from_step(e, &cur, span, &nx, out);

    lout->trig = 0;
    if (!live || !le)
        return;
    if (live->held && !live->active) {
        chop_step_t snd;
        uint16_t back = sounding(&c, abs_step, &snd);
        live->active = 1;
        live->press_step = abs_step;
        live->slice = snd.slice;
        live->offset = (back * e->step_q8) >> 8;
    }
    if (live->active && !live->held)
        live->active = 0; /* chop_render_mix fades back to the pattern */
    if (live->active)
        live_step(le, &c, live, abs_step, &cur, span, &nx, lout);
}

void chop_render_mix(chop_engine_t *e, chop_engine_t *le, chop_live_t *live, int16_t *out,
                     uint32_t n)
{
    int16_t a[32], b[32];
    while (n) {
        uint32_t m = n < 32 ? n : 32, j;
        int32_t target = live && live->active ? 32768 : 0;
        chop_engine_render(e, a, m);
        if (!le || (live->mix == 0 && target == 0)) {
            for (j = 0; j < m; j++) out[j] = a[j];
            if (le) le->now += m; /* idle and silent: only keep its clock */
        } else {
            int32_t step = 32768 / e->xf + 1;
            chop_engine_render(le, b, m);
            for (j = 0; j < m; j++) {
                int32_t g = live->mix;
                out[j] = (int16_t)((a[j] * (32768 - g) + b[j] * g) >> 15);
                if (g < target) g = g + step > target ? target : g + step;
                if (g > target) g = g - step < target ? target : g - step;
                live->mix = g;
            }
            if (live->mix == 0 && target == 0)
                chop_engine_silence(le); /* faded out: next press starts clean */
        }
        out += m;
        n -= m;
    }
}
