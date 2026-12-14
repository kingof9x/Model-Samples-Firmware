/* tx6_map: see tx6_map.h and tx6map/README.md */
#include "tx6_map.h"

/* [layout][shifted][row] -> Model:Samples CC; row 0 fader, 1 upper, 2 middle, 3 lower */
static const int8_t MAP[TX6_LAYOUT_COUNT][2][4] = {
	[TX6_OFF] = { { -1, -1, -1, -1 }, { -1, -1, -1, -1 } },
	[TX6_MIX] = {
		{ MS_CC_LEVEL, MS_CC_CUTOFF, MS_CC_DELAY, MS_CC_REVERB },
		{ MS_CC_PAN, MS_CC_RESO, MS_CC_DECAY, MS_CC_PITCH },
	},
	[TX6_PERF] = {
		{ MS_CC_LEVEL, MS_CC_PITCH, MS_CC_DECAY, MS_CC_CUTOFF },
		{ MS_CC_PAN, MS_CC_START, MS_CC_LENGTH, MS_CC_RESO },
	},
};

int tx6_param_for(int layout, int row, int shifted)
{
	if (layout < 0 || layout >= TX6_LAYOUT_COUNT || row < 0 || row > 3)
		return -1;
	return MAP[layout][shifted ? 1 : 0][row];
}

const char *tx6_layout_name(int layout)
{
	static const char *const n[TX6_LAYOUT_COUNT] = { "OFF", "MIX", "PERF" };
	return layout >= 0 && layout < TX6_LAYOUT_COUNT ? n[layout] : "?";
}

const char *tx6_param_name(int cc)
{
	switch (cc) {
	case MS_CC_PAN: return "PAN";
	case MS_CC_PITCH: return "PITCH";
	case MS_CC_DECAY: return "DECAY";
	case MS_CC_START: return "SAMPLE START";
	case MS_CC_LENGTH: return "SAMPLE LENGTH";
	case MS_CC_CUTOFF: return "CUTOFF";
	case MS_CC_RESO: return "RESONANCE";
	case MS_CC_VOLDIST: return "VOLUME+DIST";
	case MS_CC_DELAY: return "DELAY SEND";
	case MS_CC_REVERB: return "REVERB SEND";
	case MS_CC_MUTE: return "MUTE";
	case MS_CC_LEVEL: return "TRACK LEVEL";
	default: return "?";
	}
}

void tx6_cfg_default(tx6_cfg_t *c)
{
	c->layout = TX6_MIX;
	c->channel = 0;
	c->pickup = TX6_JUMP;
	c->invert_faders = 0;
}

void tx6_init(tx6_state_t *s)
{
	int t, k;

	for (t = 0; t < 6; t++) {
		s->muted[t] = 0;
		for (k = 0; k < 128; k++)
			s->cur[t][k] = s->prev_in[t][k] = -1;
	}
	s->shift = 0;
}

void tx6_set_current(tx6_state_t *s, int track, int cc, int value)
{
	if (track >= 0 && track < 6 && cc >= 0 && cc < 128)
		s->cur[track][cc] = (int16_t)value;
}

/* CATCH: 1 if the control has reached the parameter's value (or passed it since the last message) */
static int caught(tx6_state_t *s, int t, int cc, int v)
{
	int cur = s->cur[t][cc], prev = s->prev_in[t][cc];

	s->prev_in[t][cc] = (int16_t)v;
	if (cur < 0)
		return 1;                        /* unknown: nothing to catch */
	if (v - cur <= 2 && cur - v <= 2)
		return 1;
	return prev >= 0 && ((prev <= cur && v >= cur) || (prev >= cur && v <= cur));
}

static int emit(tx6_action_t *out, int n, int max, int act, int track, int cc, int value)
{
	if (n < max) {
		out[n].act = (uint8_t)act;
		out[n].track = (int8_t)track;
		out[n].cc = (uint8_t)cc;
		out[n].value = (int16_t)value;
		n++;
	}
	return n;
}

int tx6_map_feed(tx6_state_t *s, const tx6_cfg_t *c, uint8_t status, uint8_t d1, uint8_t d2,
		 tx6_action_t *out, int max, int *consumed)
{
	int n = 0, v = d2 & 127, cc = d1 & 127;

	*consumed = 0;
	if (c->layout == TX6_OFF || c->layout >= TX6_LAYOUT_COUNT || (status & 0xf0) != 0xb0 ||
	    (status & 0x0f) != c->channel || cc < TX6_CC_FADER1 || cc > TX6_CC_CUE)
		return 0;                        /* not the TX-6's: the stock OS handles it */
	*consumed = 1;

	if (cc <= TX6_CC_LOWER1 + 5) {           /* faders and knobs */
		int row = (cc - 1) / 6, t = (cc - 1) % 6, p = tx6_param_for(c->layout, row, s->shift);

		if (row == 0 && c->invert_faders)
			v = 127 - v;
		if (p < 0)
			return 0;
		if (c->pickup == TX6_CATCH && !caught(s, t, p, v))
			return 0;
		s->cur[t][p] = (int16_t)v;
		return emit(out, n, max, TX6_ACT_CC, t, p, v);
	}
	if (cc < TX6_CC_ENCODER) {               /* track buttons: toggle mute on press */
		int t = cc - TX6_CC_BUTTON1;

		if (v < 64)
			return 0;
		s->muted[t] = !s->muted[t];
		return emit(out, n, max, TX6_ACT_MUTE, t, MS_CC_MUTE, s->muted[t]);
	}
	switch (cc) {
	case TX6_CC_ENCODER: {
		int step = v < 64 ? v : v - 128;    /* 7-bit two's complement: 1 = +1, 127 = -1 */

		if (!step)
			return 0;
		return emit(out, n, max, s->shift ? TX6_ACT_PATTERN : TX6_ACT_TEMPO, -1, 0, step);
	}
	case TX6_CC_ENC_BTN:
		return v >= 64 ? emit(out, n, max, TX6_ACT_PLAYSTOP, -1, 0, 0) : 0;
	case TX6_CC_SHIFT:
		s->shift = v >= 64;
		return 0;
	default:                                 /* FX I, FX II, AUX, CUE: reserved, swallowed */
		return 0;
	}
}
