/* Slice playback with crossfades. Integer only, no division per sample.
 *
 * On the device a Chop step becomes SMPL START / length on the stock sample voice.
 * This voice is the reference for what that playback has to do to stay click-free:
 *  - every new hit fades in over 1 ms from a start placed just before the attack,
 *  - the hit it replaces fades out over the same 1 ms (a crossfade, not a cut),
 *  - a slice stops (with a 1 ms fade) where the next slice starts, so a chop never
 *    leaks the attack of the hit that followed it in the loop,
 *  - when the next trig is simply the next slice at the loop's own tempo, the voice
 *    plays through without a retrigger, so an unchopped loop plays bit for bit. */
#include "chop.h"

#define GAIN_ONE 32768
#define FADE_STEP (GAIN_ONE / e->xf + 1)

enum { V_OFF = 0, V_IN, V_ON, V_OUT };

void chop_engine_init(chop_engine_t *e, const chop_table_t *t, const int16_t *pcm,
                      uint16_t project_bpm10, uint16_t loop_bpm10)
{
    uint8_t i;
    e->t = t;
    e->pcm = pcm;
    e->native = (uint8_t)(loop_bpm10 && project_bpm10 == loop_bpm10);
    /* 48000 * 60 / 4 = 720000 samples per step at 1 BPM; * 10 for bpm10, * 256 for Q8 */
    e->step_q8 = 1843200000u / (project_bpm10 ? project_bpm10 : 1200);
    if (e->native && t->steps && t->frames < (1u << 23))
        e->step_q8 = (t->frames << 8) / t->steps; /* lock the grid to the loop exactly */
    e->tol = (e->step_q8 >> 8) / 4;
    e->xf = CHOP_XFADE;
    for (i = 0; i < CHOP_VOICES; i++)
        e->v[i].state = V_OFF;
    e->now = 0;
    e->rep_left = 0;
    e->rep_next_q8 = 0;
    e->rep_period_q8 = 0;
    e->hard_steals = 0;
    e->triggers = 0;
    e->continues = 0;
    e->log = 0;
    e->log_ctx = 0;
}

static void voice_log(chop_engine_t *e, chop_voice_t *v, uint32_t gate_t)
{
    if (e->log)
        e->log(e->log_ctx, v->born, v->src0, v->dir, gate_t - v->born + (uint32_t)e->xf / 2);
}

static void fade_out(chop_engine_t *e, chop_voice_t *v)
{
    if (v->state == V_OFF || v->state == V_OUT)
        return;
    voice_log(e, v, e->now);
    v->state = V_OUT;
    v->remain = e->xf;
    v->gstep = -FADE_STEP;
}

static uint32_t wrap_add(uint32_t pos, int32_t d, uint32_t frames)
{
    int32_t p = (int32_t)pos + d;
    while (p < 0) p += (int32_t)frames;
    while (p >= (int32_t)frames) p -= (int32_t)frames;
    return (uint32_t)p;
}

/* Start slice `slice`. piece != 0 caps the hit length (ratchet and repeat pieces, and
 * the window a reversed slice plays). through = the next trig is the next slice. */
static void start_voice(chop_engine_t *e, uint8_t slice, uint8_t flags, uint32_t offset,
                        uint32_t piece, uint8_t through)
{
    const chop_table_t *t = e->t;
    uint32_t r0 = t->start[slice], slen = t->start[slice + 1] - r0;
    chop_voice_t *v = 0;
    uint8_t i;

    /* Play-through: a forward voice is already at (or within tol of) this slice's
     * start, so the loop simply continues. No retrigger, no fade. */
    if (!(flags & CHOP_P_REVERSE) && offset == 0 && piece == 0) {
        for (i = 0; i < CHOP_VOICES; i++) {
            chop_voice_t *c = &e->v[i];
            int32_t d;
            if ((c->state != V_IN && c->state != V_ON) || c->dir != 1 || c->remain >= 0)
                continue;
            d = (int32_t)c->pos - (int32_t)r0;
            if (d > (int32_t)t->frames / 2) d -= (int32_t)t->frames;
            if (d < -(int32_t)t->frames / 2) d += (int32_t)t->frames;
            if (d >= -(int32_t)e->tol && d <= (int32_t)e->tol) {
                c->slice = slice;
                c->remain = through ? -1 : (int32_t)slen - d;
                if (c->remain >= 0 && c->remain < e->xf) c->remain = e->xf;
                e->continues++;
                return;
            }
        }
    }

    for (i = 0; i < CHOP_VOICES; i++)
        fade_out(e, &e->v[i]);
    for (i = 0; i < CHOP_VOICES && !v; i++)
        if (e->v[i].state == V_OFF)
            v = &e->v[i];
    if (!v) {
        /* All voices still fading: take the quietest. Counted, should stay 0. */
        v = &e->v[0];
        for (i = 1; i < CHOP_VOICES; i++)
            if (e->v[i].gain < v->gain)
                v = &e->v[i];
        if (v->gain > 0)
            e->hard_steals++;
    }

    v->slice = slice;
    v->gain = 0;
    v->gstep = FADE_STEP;
    v->state = V_IN;
    if (flags & CHOP_P_REVERSE) {
        uint32_t win = piece && piece < slen ? piece : slen;
        v->dir = -1;
        v->pos = wrap_add(r0, (int32_t)win - 1, t->frames);
        v->remain = (int32_t)win;
    } else {
        v->dir = 1;
        v->pos = wrap_add(r0, (int32_t)offset, t->frames);
        if (through && piece == 0)
            v->remain = -1;
        else {
            v->remain = (int32_t)(slen > offset ? slen - offset : (uint32_t)e->xf);
            if (piece && (int32_t)piece < v->remain) v->remain = (int32_t)piece;
        }
        if (v->remain >= 0 && v->remain < e->xf) v->remain = e->xf;
    }
    v->born = e->now;
    v->src0 = v->pos;
    e->triggers++;
}

void chop_engine_trigger(chop_engine_t *e, const chop_play_t *p)
{
    uint32_t piece = 0;
    if (!p->trig)
        return;
    if ((p->flags & CHOP_P_LATCH) && e->rep_left == 255) {
        e->rep_slice = p->slice; /* next retrigger plays the new slice, same phase */
        return;
    }
    e->rep_left = 0;
    if (p->period_q8) {
        e->rep_left = 255;
        e->rep_period_q8 = p->period_q8;
    } else if (p->ratchet > 1) {
        e->rep_left = (uint8_t)(p->ratchet - 1);
        e->rep_period_q8 = p->span_q8 / p->ratchet;
    }
    if (e->rep_left) {
        e->rep_slice = p->slice;
        e->rep_flags = (uint8_t)(p->flags & CHOP_P_REVERSE);
        e->rep_offset = p->offset;
        e->rep_next_q8 = (int32_t)e->rep_period_q8;
        piece = e->rep_period_q8 >> 8;
    } else if (p->flags & CHOP_P_REVERSE) {
        piece = p->span_q8 >> 8;
    }
    start_voice(e, p->slice, p->flags, p->offset, piece, p->seq_next && !e->rep_left);
}

void chop_engine_render(chop_engine_t *e, int16_t *out, uint32_t n)
{
    const int16_t *pcm = e->pcm;
    uint32_t frames = e->t->frames, j;
    uint8_t i;
    for (j = 0; j < n; j++) {
        int32_t acc = 0;
        if (e->rep_left) {
            if (e->rep_next_q8 < 256) {
                start_voice(e, e->rep_slice, e->rep_flags, e->rep_offset,
                            e->rep_period_q8 >> 8, 0);
                e->rep_next_q8 += (int32_t)e->rep_period_q8;
                if (e->rep_left != 255) e->rep_left--;
            }
            e->rep_next_q8 -= 256;
        }
        for (i = 0; i < CHOP_VOICES; i++) {
            chop_voice_t *v = &e->v[i];
            if (v->state == V_OFF)
                continue;
            acc += (pcm[v->pos] * v->gain) >> 15;
            v->pos = v->dir > 0 ? (v->pos + 1 == frames ? 0 : v->pos + 1)
                                : (v->pos == 0 ? frames - 1 : v->pos - 1);
            v->gain += v->gstep;
            if (v->state == V_IN && v->gain >= GAIN_ONE) {
                v->gain = GAIN_ONE;
                v->gstep = 0;
                v->state = V_ON;
            }
            if (v->remain > 0)
                v->remain--;
            if (v->state == V_OUT) {
                if (v->gain <= 0 || v->remain == 0) {
                    v->gain = 0;
                    v->state = V_OFF;
                }
            } else if (v->remain >= 0 && v->remain <= e->xf) {
                /* gate: fade so the voice is silent exactly at its end */
                voice_log(e, v, e->now + 1);
                v->state = V_OUT;
                v->gstep = -(v->gain / (v->remain ? v->remain : 1)) - 1;
            }
        }
        if (acc > 32767) acc = 32767;
        if (acc < -32768) acc = -32768;
        out[j] = (int16_t)acc;
        e->now++;
    }
}

void chop_engine_flush_log(chop_engine_t *e)
{
    uint8_t i;
    for (i = 0; i < CHOP_VOICES; i++)
        if (e->v[i].state == V_IN || e->v[i].state == V_ON)
            voice_log(e, &e->v[i], e->now);
}

void chop_engine_silence(chop_engine_t *e)
{
    uint8_t i;
    for (i = 0; i < CHOP_VOICES; i++) {
        if (e->v[i].state == V_IN || e->v[i].state == V_ON)
            voice_log(e, &e->v[i], e->now);
        e->v[i].state = V_OFF;
        e->v[i].gain = 0;
    }
    e->rep_left = 0;
}
