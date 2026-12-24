/*
 * stretch: real-time, tempo-locked time-stretch for one Model:Samples voice.
 *
 * Three algorithms share one voice:
 *   ST_STD    stock playback (no stretch), for reference
 *   ST_AKAI   cycle-repeat stretch: every `cyc` output frames the read head
 *             jumps to where the loop should be, then plays on at its own
 *             pitch. Grainy, metallic at big ratios. Clean-room version of the
 *             method drumkilla's stretch mod describes (its source isn't
 *             published); see README.md.
 *   ST_CLEAN  WSOLA: every `hop` frames a new segment starts near where the
 *             loop should be, at the offset (within +-search frames) whose
 *             waveform best matches what is playing now, and the two are
 *             crossfaded over the hop. The search for the next hop is spread
 *             over the current one, a few candidates per block, so the CPU
 *             load stays flat. Matching uses the sum of absolute
 *             differences on every `decim`-th sample, so it needs no
 *             multiplies; one multiply per output frame for the crossfade.
 *
 * Fixed point and integer only, sized for a ColdFire V4 (MCF54415, no FPU,
 * no DSP). 64-bit maths happens only once per hop or cycle.
 *
 * Timing is locked to the sequencer: the caller advances a position in
 * sixteenths (Q32) and the voice maps it to a source frame with
 * fps16 = source frames per sixteenth. A tempo change only changes how fast
 * that position moves, so the loop can never drift from the pattern.
 *
 * MIT License, see ../LICENSE.
 */
#ifndef STRETCH_H
#define STRETCH_H

#include <stdint.h>

enum { ST_STD = 0, ST_AKAI = 1, ST_CLEAN = 2 };

typedef struct {
    const int16_t *pcm;  /* mono 16-bit sample data */
    uint32_t len;        /* frames */
    uint8_t  loop;       /* 1: reads past the end wrap to the start (loops);
                            0: silence past the end (one-shots) */
} st_src_t;

typedef struct { uint32_t i, f; } st_cur_t;   /* frame index + Q16 fraction */

typedef struct {
    /* settings (set before st_trig; can change between renders) */
    uint8_t  algo;       /* ST_* */
    uint16_t cyc;        /* AKAI cycle / CLEAN hop, frames (20..4096) */
    uint16_t search;     /* CLEAN: search half-width, frames */
    uint16_t match;      /* CLEAN: frames compared per candidate (0 = hop) */
    uint8_t  decim;      /* CLEAN: compare every decim-th frame (1..16) */
    uint16_t xfade;      /* AKAI: declick fade at each jump, frames (0 = hard cut) */
    uint32_t pitch_q16;  /* read rate, 65536 = original pitch */

    /* timing */
    uint32_t fps16_q16;  /* source frames per sixteenth, Q16 */
    uint32_t len16;      /* loop length in sixteenths */

    /* state */
    uint64_t seq_q32;    /* sixteenths since the trig, Q32 */
    uint32_t ph;         /* frames left in the current cycle/hop */
    uint32_t hop;        /* length of the current cycle/hop */
    int32_t  w, dw;      /* crossfade weight, Q24 */
    st_cur_t cur;        /* current segment read head */
    st_cur_t tail;       /* previous segment, fading out */
    uint8_t  fading;
    uint8_t  done;

    /* CLEAN: the search for the next hop runs a few candidates per block
     * while the current hop plays, so no block carries a whole search. */
    uint32_t s_tail;     /* where the current segment will be at the next hop */
    uint32_t s_tgt;      /* predicted target at the next hop */
    uint32_t s_k, s_n;   /* candidates done / total */
    uint32_t s_best;     /* best distance so far */
    int32_t  s_bestc;    /* best candidate so far */
    int32_t  s_c0;       /* coarse winner (centre of the fine pass) */
    uint8_t  s_on;

    /* counters for the PC harness (cheap; left in on the device too) */
    uint32_t n_hops, n_cand, n_points;
    uint32_t max_dev;    /* CLEAN: largest |chosen start - target|, frames */
    uint64_t sum_dev;
} st_voice_t;

/* Fill in defaults for an algorithm. */
void st_defaults(st_voice_t *v, int algo);

/* Start a note. len16 = loop length in sixteenths at the project tempo
 * (from fname_tempo or the menu). len16 = 0 means "no stretch" (STD). */
void st_trig(st_voice_t *v, const st_src_t *s, uint32_t len16);

/* Sixteenths per output frame in Q32 for a tempo in tenths of a BPM at sr. */
uint32_t st_dseq_q32(uint32_t bpm_x10, uint32_t sr);

/* Render n frames. dseq_q32 = how far the sequencer moves per frame
 * (st_dseq_q32 of the current tempo), so tempo can change per block. */
void st_render(st_voice_t *v, const st_src_t *s, int16_t *out, uint32_t n,
               uint32_t dseq_q32);

#endif
