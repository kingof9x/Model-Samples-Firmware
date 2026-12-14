/* tx6_map: turn what a teenage engineering TX-6 sends in controller mode into Model:Samples actions.
 *
 * Portable C99, no heap, no floats, no OS calls. The caller feeds raw MIDI bytes (one 3-byte channel message at a
 * time); tx6_map_feed() fills a list of actions. On the device each action becomes a call into the stock OS: a CC
 * applied to a track as if it had arrived on that track's MIDI channel, a mute toggle, a tempo nudge, play/stop.
 * On the PC harness the actions are printed.
 *
 * What the TX-6 sends is from TE's guide (MIDI reference, "outgoing midi messages in controller mode") and
 * darnfish/tx-6-midi-events (decoded over BLE, Jan 2023). Items marked UNVERIFIED in tx6map/README.md are settled by
 * the Web MIDI monitor test on Callum's TX-6 (firmware 1.3.3); the defaults below are the best guess until then.
 */
#ifndef TX6_MAP_H
#define TX6_MAP_H

#include <stdint.h>

/* --- what the TX-6 sends (controller mode, channel 1) --- */
#define TX6_CC_FADER1   1          /* faders 1-6: CC 1-6 */
#define TX6_CC_UPPER1   7          /* upper knobs 1-6: CC 7-12 */
#define TX6_CC_MIDDLE1  13         /* middle knobs 1-6: CC 13-18 */
#define TX6_CC_LOWER1   19         /* lower knobs 1-6: CC 19-24 */
#define TX6_CC_BUTTON1  25         /* track buttons 1-6: CC 25-30, 127 pressed, 0 released */
#define TX6_CC_ENCODER  31         /* relative: 1 = one step right, 127 = one step left (two's complement) */
#define TX6_CC_ENC_BTN  32
#define TX6_CC_FX1      33
#define TX6_CC_FX2      34
#define TX6_CC_SHIFT    35
#define TX6_CC_AUX      36
#define TX6_CC_CUE      37

/* --- Model:Samples track parameter CCs (Appendix A of the manual, as listed on midi.guide) --- */
#define MS_CC_PAN        10
#define MS_CC_PITCH      16
#define MS_CC_DECAY      80
#define MS_CC_START      19
#define MS_CC_LENGTH     20
#define MS_CC_CUTOFF     74
#define MS_CC_RESO       71
#define MS_CC_VOLDIST    7
#define MS_CC_DELAY      12
#define MS_CC_REVERB     13
#define MS_CC_MUTE       94
#define MS_CC_LEVEL      95

enum tx6_layout {
	TX6_OFF,                   /* the mod does nothing: every message goes to the stock OS */
	TX6_MIX,                   /* default: faders = track level, knobs = cutoff / delay send / reverb send */
	TX6_PERF,                  /* faders = track level, knobs = pitch / decay / cutoff */
	TX6_LAYOUT_COUNT
};

enum tx6_pickup {
	TX6_JUMP,                  /* the parameter jumps to the TX-6 control at once */
	TX6_CATCH                  /* nothing happens until the control passes the parameter's current value */
};

enum tx6_act {
	TX6_ACT_CC,                /* set track parameter: track 0-5, cc = MS_CC_*, value 0-127 */
	TX6_ACT_MUTE,              /* track 0-5, value 1 mute, 0 unmute */
	TX6_ACT_TEMPO,             /* value = signed nudge in BPM */
	TX6_ACT_PATTERN,           /* value = signed pattern step */
	TX6_ACT_PLAYSTOP           /* toggle play/stop */
};

typedef struct {
	uint8_t act;
	int8_t track;              /* -1 when the action is not for one track */
	uint8_t cc;
	int16_t value;
} tx6_action_t;

typedef struct {
	uint8_t layout;            /* enum tx6_layout */
	uint8_t channel;           /* TX-6 channel, 0-15 (default 0 = MIDI channel 1) */
	uint8_t pickup;            /* enum tx6_pickup */
	uint8_t invert_faders;     /* 1 if the TX-6 sends 127 with the fader at the bottom (to be checked) */
} tx6_cfg_t;

typedef struct {
	uint8_t muted[6];          /* the mod's view of the mute state; the device port reads the OS's own */
	uint8_t shift;             /* SHIFT held */
	int16_t cur[6][128];       /* last known value of each track parameter (-1 unknown), for CATCH */
	int16_t prev_in[6][128];   /* last value the TX-6 sent for it (-1 none), for CATCH */
} tx6_state_t;

void tx6_cfg_default(tx6_cfg_t *c);
void tx6_init(tx6_state_t *s);

/* The OS tells the mod a parameter's value (after a knob turn on the Model:Samples, a pattern change...), so CATCH
 * knows where the parameter really is. */
void tx6_set_current(tx6_state_t *s, int track, int cc, int value);

/* Feed one channel message. Returns how many actions were written to out (at most max). *consumed is set to 1 when
 * the stock OS must NOT also see this message (it was the TX-6's), 0 when it should go on to the stock OS unchanged. */
int tx6_map_feed(tx6_state_t *s, const tx6_cfg_t *c, uint8_t status, uint8_t d1, uint8_t d2,
		 tx6_action_t *out, int max, int *consumed);

/* The parameter a TX-6 control drives in a layout: MS_CC_*, or -1 when the control has no parameter there.
 * row: 0 fader, 1 upper knob, 2 middle knob, 3 lower knob; shifted: SHIFT held. */
int tx6_param_for(int layout, int row, int shifted);

const char *tx6_param_name(int cc);
const char *tx6_layout_name(int layout);

#endif
