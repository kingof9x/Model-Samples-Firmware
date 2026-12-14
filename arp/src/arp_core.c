/* arp_core: see arp_core.h. Note order logic ported from Modded Cycles tools/machines/arp/arp.c (MIT). */
#include "arp_core.h"

static const char *const MODE_NAME[ARP_MODE_COUNT] = { "UP", "DOWN", "UPDN", "RAND", "PLAY", "OFF" };

const char *arp_mode_name(int mode)
{
	return mode >= 0 && mode < ARP_MODE_COUNT ? MODE_NAME[mode] : "?";
}

void arp_init(arp_state_t *s)
{
	int i;

	for (i = 0; i < ARP_MAXN; i++)
		s->held[i] = 0;
	s->n = 0;
	s->last = 0;
	s->pos = 0;
	s->dir = 1;
	s->seed = 0x2545f491u;               /* same start value as Modded Cycles */
}

int arp_note_on(arp_state_t *s, arp_cfg_t cfg, int note)
{
	int i;

	if (note < 0 || note > 127)
		return ARP_PASS;
	if (arp_cfg_mode(cfg) == ARP_OFF) {      /* stock retrig */
		s->n = 0;
		return ARP_PASS;
	}
	if (!s->n) {                             /* first note: stock retrig starts with it */
		s->last = (uint8_t)note;
		s->dir = 1;
		s->pos = 0;
		s->held[0] = (uint8_t)note;
		s->n = 1;
		return ARP_START;
	}
	for (i = 0; i < s->n; i++)               /* already held: nothing to add */
		if (s->held[i] == note)
			return ARP_ABSORB;
	if (s->n < ARP_MAXN)
		s->held[s->n++] = (uint8_t)note;
	return ARP_ABSORB;
}

int arp_note_off(arp_state_t *s, int note)
{
	int i;

	for (i = 0; i < s->n; i++)
		if (s->held[i] == note) {
			for (s->n--; i < s->n; i++)
				s->held[i] = s->held[i + 1];
			return s->n ? ARP_ABSORB : ARP_STOP;
		}
	return ARP_PASS;
}

/* Smallest (up) or largest (!up) note of the sequence (held notes + 12 x octave, at most 127) strictly beyond ref;
 * -1 if none. */
static int beyond(const arp_state_t *s, int octs, int ref, int up)
{
	int i, v, best = -1;

	for (i = 0; i < s->n * octs; i++) {
		v = s->held[i % s->n] + 12 * (i / s->n);
		if (v <= 127 && (up ? v > ref && (best < 0 || v < best) : v < ref && v > best))
			best = v;
	}
	return best;
}

int arp_next(arp_state_t *s, arp_cfg_t cfg)
{
	int mode = arp_cfg_mode(cfg), octs = arp_cfg_octaves(cfg), len, v, up;
	unsigned p;

	if (!s->n || mode == ARP_OFF)
		return -1;
	len = s->n * octs;
	if (mode >= ARP_RAND) {                  /* RAND, PLAY: by position in the sequence */
		if (mode == ARP_RAND) {
			s->seed = s->seed * 1103515245u + 12345u;
			p = (s->seed >> 16) % (unsigned)len;
			if (len > 1 && p == s->pos)  /* never the same position twice in a row */
				p = (p + 1) % (unsigned)len;
		} else
			p = (s->pos + 1u) % (unsigned)len;
		s->pos = (uint8_t)p;
		v = s->held[p % s->n] + 12 * (int)(p / s->n);
		if (v > 127)
			v = s->held[p % s->n];
	} else {                                 /* UP, DOWN, UPDN: from the last note played, robust to list changes */
		up = mode == ARP_UPDN ? s->dir > 0 : mode == ARP_UP;
		v = beyond(s, octs, s->last, up);
		if (v < 0 && mode == ARP_UPDN) { /* at the end: turn round without replaying the end note */
			s->dir = (int8_t)-s->dir;
			up = !up;
			v = beyond(s, octs, s->last, up);
		}
		if (v < 0 && mode != ARP_UPDN)   /* at the end: start again from the other end */
			v = beyond(s, octs, up ? -1 : 128, up);
		if (v < 0)
			v = s->last;
	}
	s->last = (uint8_t)v;
	return v;
}
