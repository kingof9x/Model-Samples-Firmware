/*
 * Chop and Live Chop engine for modded-samples (Model:Samples, ColdFire MCF54415).
 *
 * Portable C99, integer and fixed-point only: no float, no division in the audio loop,
 * no malloc, no global state. Everything lives in caller-owned structs, so the same
 * code runs in the PC harness and on the device.
 *
 * Three layers share one slice table and one set of moves:
 *
 *   chop_slice.c  slice table: equal or transient slicing, slice roles (kick/snare/hat)
 *   chop_moves.c  Chop (sequenced, saved with the pattern), Commit, Live Chop (held)
 *   chop_play.c   playback voices with crossfades (the PC stand-in for the sample voice)
 *
 * Time units: a "step" is a 1/16 note, as on the Model:Samples sequencer. Sample counts
 * are at 48 kHz. Durations that need fractions of a sample are Q8 (sample * 256).
 */
#ifndef CHOP_H
#define CHOP_H

#include <stdint.h>

#define CHOP_MAX_SLICES 32

/* ---------------------------------------------------------------- slice table */

enum chop_detect { CHOP_DETECT_EQUAL = 0, CHOP_DETECT_TRANSIENT = 1 };
enum chop_role { CHOP_ROLE_OTHER = 0, CHOP_ROLE_KICK, CHOP_ROLE_SNARE, CHOP_ROLE_HAT };

/* Stored with the sound (about 170 bytes). start[count] == frames closes the last slice. */
typedef struct {
    uint32_t frames;                      /* sample length in frames                 */
    uint16_t steps;                       /* loop length in 1/16 steps (bars * 16)   */
    uint8_t count;                        /* slices: 8, 16 or 32                     */
    uint8_t detect;                       /* enum chop_detect                        */
    uint32_t start[CHOP_MAX_SLICES + 1];  /* play start of each slice, in frames     */
    uint8_t role[CHOP_MAX_SLICES];        /* enum chop_role                          */
    uint8_t level[CHOP_MAX_SLICES];       /* attack loudness, log2 scale, 0..255     */
} chop_table_t;

/* Build the table once, when the sample is assigned. pcm is mono 16-bit at 48 kHz.
 * count is clamped so a slice is at least one step long. Uses O(1) extra memory. */
void chop_table_build(chop_table_t *t, const int16_t *pcm, uint32_t frames,
                      uint16_t steps, uint8_t count, uint8_t detect);

/* Steps per slice in the source loop (1 for 16th slices). */
uint16_t chop_steps_per_slice(const chop_table_t *t);

/* ---------------------------------------------------------------- pattern steps */

#define CHOP_F_REVERSE 0x01u   /* play the slice backwards, ending on its attack   */

/* One pattern step. This is also what Commit writes: a "normal" slice step that the
 * pattern can hold without Chop (trig, slice lock, reverse, ratchet). */
typedef struct {
    uint8_t trig;     /* 0 = no trig here, the previous slice plays on */
    uint8_t slice;
    uint8_t flags;    /* CHOP_F_*                                       */
    uint8_t ratchet;  /* 1 = single hit, 2..4 = retriggers in the step  */
    uint8_t move;     /* enum chop_move that produced it (display only) */
} chop_step_t;

/* Fills a pattern that plays the loop straight through: one trig per slice. */
void chop_pattern_straight(const chop_table_t *t, chop_step_t *pat, uint16_t len);

/* ---------------------------------------------------------------- Chop (sequenced) */

enum chop_move {
    CHOP_MOVE_NONE = 0,
    CHOP_MOVE_SWAP,      /* swap for another slice of the same role (kick for kick) */
    CHOP_MOVE_SHUFFLE,   /* any slice                                               */
    CHOP_MOVE_REVERSE,   /* reversed slice                                          */
    CHOP_MOVE_STUTTER,   /* repeat the previous slice                               */
    CHOP_MOVE_RATCHET,   /* 2, 3 or 4 retriggers (last beat of a bar)               */
    CHOP_MOVE_HALFTIME,  /* a beat played at half speed: every other slice twice    */
    CHOP_MOVE_FILL,      /* snare roll on the last half of a fill bar               */
    CHOP_MOVE_COUNT
};

enum chop_style {
    CHOP_STYLE_ROLLER = 0, /* subtle: swaps and stutters                */
    CHOP_STYLE_JUNGLE,     /* classic amen chops: everything            */
    CHOP_STYLE_HALFTIME,   /* half-time phrases                         */
    CHOP_STYLE_GLITCH,     /* ratchets and stutters anywhere            */
    CHOP_STYLE_RANDOM,     /* shuffles                                  */
    CHOP_STYLE_COUNT
};

/* Track Setup > Chop. Saved with the pattern. */
typedef struct {
    uint8_t amount;      /* 0..100: chance that a trig gets a move. 0 = Chop off  */
    uint8_t style;       /* enum chop_style                                        */
    uint8_t fill_every;  /* 0 = no fills, 4 or 8: fill on the last bar of phrase   */
    uint16_t seed;       /* same seed = same chop, every time the pattern plays    */
} chop_params_t;

#define CHOP_NO_LOCK 0xFFu
/* Optional p-locks per step (amount / style); CHOP_NO_LOCK = use the track value. */
typedef struct {
    uint8_t amount;
    uint8_t style;
} chop_lock_t;

/* Chop one step. pat is the pattern the user programmed (or chop_pattern_straight),
 * len its length in steps (1..64), locks may be NULL. abs_bar counts bars since the
 * pattern started (it only matters for fills). Stateless: the result depends only on
 * the arguments, so the same pattern is chopped the same way on every pass. */
void chop_resolve(const chop_table_t *t, const chop_params_t *p, const chop_step_t *pat,
                  const chop_lock_t *locks, uint16_t len, uint16_t step, uint32_t abs_bar,
                  chop_step_t *out);

/* Commit: write the chop into out[0..len-1] as normal steps (pass 0 of the pattern). */
void chop_commit(const chop_table_t *t, const chop_params_t *p, const chop_step_t *pat,
                 const chop_lock_t *locks, uint16_t len, chop_step_t *out);

/* ---------------------------------------------------------------- Live Chop (held) */

enum chop_live_move {
    CHOP_LIVE_ROLL = 0,  /* key 1: retrigger the playing slice at the rate          */
    CHOP_LIVE_STUTTER,   /* key 2: beat repeat, loop the audio from the press point */
    CHOP_LIVE_REVERSE,   /* key 3: every slice reversed                             */
    CHOP_LIVE_HALFTIME,  /* key 4: half speed from the press point                  */
    CHOP_LIVE_SHUFFLE,   /* key 5: a random slice every rate                        */
    CHOP_LIVE_SWAP,      /* key 6: every trig swapped within its role               */
    CHOP_LIVE_FILL,      /* key 7: snare roll that speeds up each beat              */
    CHOP_LIVE_SCATTER,   /* key 8: full Chop (jungle style, amount 100)             */
    CHOP_LIVE_COUNT
};

/* Rates for keys 9..16, in 1/12 step: 1 bar, 1/2, 1/4, 1/8, 1/8T, 1/16, 1/32, 1/64. */
extern const uint8_t chop_live_rates[8];

/* RAM only, never saved. */
typedef struct {
    uint8_t held;        /* key combination is down                 */
    uint8_t active;      /* the move is running (from the next step) */
    uint8_t move;
    uint8_t rate;        /* index into chop_live_rates               */
    uint32_t press_step; /* absolute step the move started on        */
    uint8_t slice;       /* slice captured at the start              */
    uint32_t offset;     /* frames into that slice at the start      */
    int32_t mix;         /* 0 = pattern, 32768 = Live Chop (Q15)     */
} chop_live_t;

void chop_live_press(chop_live_t *l, uint8_t move, uint8_t rate);
void chop_live_release(chop_live_t *l);

/* ---------------------------------------------------------------- playback */

#define CHOP_P_REVERSE CHOP_F_REVERSE
#define CHOP_P_LATCH   0x02u  /* keep the running repeat's phase, only change its slice */

/* What the engine plays at a step boundary. Built by chop_play_from_step / Live Chop. */
typedef struct {
    uint8_t trig;       /* 0 = leave the voices alone                              */
    uint8_t slice;
    uint8_t flags;      /* CHOP_P_*                                                */
    uint8_t ratchet;    /* hits spread over span (1 = single)                      */
    uint8_t seq_next;   /* the next trig is the following slice: play through      */
    uint32_t span_q8;   /* time until the next trig, samples Q8                    */
    uint32_t period_q8; /* != 0: retrigger every period until the next trig        */
    uint32_t offset;    /* frames into the slice to start from (resync)            */
} chop_play_t;

#define CHOP_VOICES 6
#define CHOP_XFADE 48   /* crossfade, gate fade and fade-in length: 1 ms */

typedef struct {
    uint8_t state;      /* 0 off, 1 fade in, 2 on, 3 fade out */
    int8_t dir;
    uint8_t slice;
    uint32_t pos;       /* read position, frames */
    int32_t gain;       /* Q15 */
    int32_t gstep;
    int32_t remain;     /* samples until the gate closes, -1 = no gate */
    uint32_t born;      /* engine clock at start (for the log)          */
    uint32_t src0;      /* read position at start (for the log)         */
} chop_voice_t;

typedef void (*chop_log_fn)(void *ctx, uint32_t t, uint32_t src, int dir, uint32_t len);

typedef struct {
    const chop_table_t *t;
    const int16_t *pcm;
    uint8_t native;        /* project tempo == loop tempo: sequential slices play through */
    uint32_t step_q8;      /* samples per step, Q8                                        */
    uint32_t tol;          /* play-through tolerance, frames                              */
    int32_t xf;            /* fade length, CHOP_XFADE (1 only for the click test control) */
    chop_voice_t v[CHOP_VOICES];
    uint32_t now;          /* engine clock, samples                                       */
    /* running repeat / ratchet */
    uint8_t rep_slice, rep_flags, rep_left;  /* rep_left 255 = until next trig */
    int32_t rep_next_q8;   /* time to next retrigger, Q8                                  */
    uint32_t rep_period_q8;
    uint32_t rep_offset;
    /* stats */
    uint32_t hard_steals;
    uint32_t triggers;
    uint32_t continues;
    chop_log_fn log;
    void *log_ctx;
} chop_engine_t;

/* bpm10 = tempo * 10 (1740 = 174.0). Loop tempo comes from the file name tag. */
void chop_engine_init(chop_engine_t *e, const chop_table_t *t, const int16_t *pcm,
                      uint16_t project_bpm10, uint16_t loop_bpm10);
/* Turn a resolved step (and the next trig step) into a play instruction. */
void chop_play_from_step(const chop_engine_t *e, const chop_step_t *s, uint16_t span_steps,
                         const chop_step_t *next, chop_play_t *out);
void chop_engine_trigger(chop_engine_t *e, const chop_play_t *p);
void chop_engine_render(chop_engine_t *e, int16_t *out, uint32_t n);
/* Log every voice still sounding (end of a test render). */
void chop_engine_flush_log(chop_engine_t *e);

/* ---------------------------------------------------------------- sequencer glue */

/* One step of the sequencer, called by the device's step hook (and the PC harness).
 * e plays the pattern (with Chop), le plays Live Chop. The pattern engine always
 * gets its step, also while Live Chop is held; chop_render_mix crossfades between
 * the two (1 ms), so letting go lands exactly where the pattern is. live and le may
 * be NULL. abs_step counts steps since play started. */
void chop_sequence_step(chop_engine_t *e, chop_engine_t *le, const chop_params_t *p,
                        const chop_step_t *pat, const chop_lock_t *locks, uint16_t len,
                        uint32_t abs_step, chop_live_t *live, chop_play_t *out,
                        chop_play_t *lout);
void chop_render_mix(chop_engine_t *e, chop_engine_t *le, chop_live_t *live, int16_t *out,
                     uint32_t n);
/* Stop every voice and repeat at once (only for voices already inaudible). */
void chop_engine_silence(chop_engine_t *e);

#endif
