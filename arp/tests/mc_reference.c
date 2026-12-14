/* Reference for the differential test: the note-order part of Modded Cycles' arp.c (tools/machines/arp/arp.c,
 * MIT, 18nelli18 and Modded-Cycles contributors), kept as close to the original text as possible. Only the parts that
 * touched Model:Cycles OS addresses are cut: the event is a small struct instead of the OS's 80-byte event, the
 * settings come in as an argument instead of ui_cfg[], and live rec (rec, post) is left out. test_arp.c drives this and
 * arp_core.c with the same random key presses and checks they play the same notes. */
#include "mc_reference.h"

typedef unsigned char u8;
typedef signed char s8;
typedef unsigned int u32;

enum { M_UP, M_DOWN, M_UPDN, M_RAND, M_PLAY, M_OFF, M_COUNT };
#define MAXN 12

struct trk {
	u8 held[MAXN];
	u8 n, last, pos;
	s8 dir;
};
static struct trk st[6];
static u32 seed = 0x2545f491;

void mc_reset(void)
{
	int i;

	for (i = 0; i < 6; i++)
		st[i].n = 0;
	seed = 0x2545f491;
}

static int mode_of(int c)
{
	c &= 7;
	return c < M_COUNT ? c : M_UP;
}

/* arp_filter, live play events only. Returns what the OS would do with the event: MC_PASS (unchanged), MC_IGNORE
 * (EV_SRC set to -1) or MC_STOP (note rewritten to the current note: the OS stops the retrig). */
int mc_filter(int t, int on, int n, int c)
{
	struct trk *s = &st[t];
	u32 i;

	if (on) {
		if (n > 127)
			return MC_PASS;
		if (mode_of(c) == M_OFF) {
			s->n = 0;
			return MC_PASS;
		}
		if (!s->n) {
			s->last = n;
			s->dir = 1;
			s->pos = 0;
			s->held[0] = n;
			s->n = 1;
			return MC_PASS;
		}
		for (i = 0; i < s->n; i++)
			if (s->held[i] == n)
				return MC_IGNORE;
		if (s->n < MAXN)
			s->held[s->n++] = n;
		return MC_IGNORE;
	}
	for (i = 0; i < s->n; i++)
		if (s->held[i] == n) {
			for (s->n--; i < s->n; i++)
				s->held[i] = s->held[i + 1];
			return s->n ? MC_IGNORE : MC_STOP;
		}
	return MC_PASS;
}

static int beyond(struct trk *s, int octs, int ref, int up)
{
	int i, v, best = -1;

	for (i = 0; i < s->n * octs; i++) {
		v = s->held[i % s->n] + 12 * (i / s->n);
		if (v <= 127 && (up ? v > ref && (best < 0 || v < best) : v < ref && v > best))
			best = v;
	}
	return best;
}

/* arp_copy: the note a retrig repeat plays; -1 when the original leaves the copied note unchanged */
int mc_copy(int t, int c)
{
	u32 p, len;
	int mode, octs, v, up;
	struct trk *s;

	if (t > 5 || !st[t].n)
		return -1;
	s = &st[t];
	mode = mode_of(c);
	octs = ((c >> 3) & 3) + 1;
	len = s->n * octs;
	if (mode == M_OFF)
		return -1;
	if (mode >= M_RAND) {
		if (mode == M_RAND) {
			seed = seed * 1103515245 + 12345;
			p = (seed >> 16) % len;
			if (len > 1 && p == s->pos)
				p = (p + 1) % len;
		} else
			p = (s->pos + 1) % len;
		s->pos = p;
		v = s->held[p % s->n] + 12 * (p / s->n);
		if (v > 127)
			v = s->held[p % s->n];
	} else {
		up = mode == M_UPDN ? s->dir > 0 : mode == M_UP;
		v = beyond(s, octs, s->last, up);
		if (v < 0 && mode == M_UPDN) {
			s->dir = -s->dir;
			up = !up;
			v = beyond(s, octs, s->last, up);
		}
		if (v < 0 && mode != M_UPDN)
			v = beyond(s, octs, up ? -1 : 128, up);
		if (v < 0)
			v = s->last;
	}
	s->last = v;
	return v;
}
