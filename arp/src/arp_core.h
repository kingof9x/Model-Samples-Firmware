/* arp_core: the modded-samples arpeggiator, as portable C.
 *
 * Ported from the Modded Cycles arpeggiator (tools/machines/arp/arp.c, MIT, 18nelli18 and contributors; see
 * arp/NOTICE.md). The note order logic is the same as on the Model:Cycles, where it is tested on hardware. Everything
 * that touched Model:Cycles OS addresses is gone: the caller (the PC harness now, the Model:Samples hooks later) feeds
 * key presses in and asks for the next note at each retrig repeat.
 *
 * How it sits on the OS (same design as Modded Cycles): the stock retrig keeps the rhythm. The first held note starts
 * the stock retrig. Each retrig repeat asks arp_next() which note to play. Extra notes join the running arp without
 * restarting the rhythm. Releasing the last note stops the retrig the stock way.
 *
 * No heap, no floats, no libc. Safe to call from the audio interrupt: every call is bounded (at most MAXN * 4 notes
 * scanned).
 */
#ifndef ARP_CORE_H
#define ARP_CORE_H

#include <stdint.h>

#define ARP_MAXN 12                      /* held notes per track */

enum arp_mode {
	ARP_UP,                          /* lowest to highest, then again (default) */
	ARP_DOWN,                        /* highest to lowest */
	ARP_UPDN,                        /* up then down, ends not repeated */
	ARP_RAND,                        /* random, never the same note twice in a row */
	ARP_PLAY,                        /* in the order the keys were pressed */
	ARP_OFF,                         /* stock retrig: the last note pressed repeats */
	ARP_MODE_COUNT
};

/* Settings, one byte per track, saved with the pattern. Same packing as Modded Cycles:
 * bits 0-2 = mode (6 and 7 read as UP), bits 3-4 = octaves - 1. 0 = UP, 1 octave, which with one held note is
 * exactly the stock retrig, so old projects behave as before. */
typedef uint8_t arp_cfg_t;

static inline int arp_cfg_mode(arp_cfg_t c)
{
	int m = c & 7;
	return m < ARP_MODE_COUNT ? m : ARP_UP;
}
static inline int arp_cfg_octaves(arp_cfg_t c) { return ((c >> 3) & 3) + 1; }
static inline arp_cfg_t arp_cfg_make(int mode, int octaves)
{
	if (mode < 0 || mode >= ARP_MODE_COUNT)
		mode = ARP_UP;
	if (octaves < 1)
		octaves = 1;
	if (octaves > 4)
		octaves = 4;
	return (arp_cfg_t)(mode | ((octaves - 1) << 3));
}

typedef struct {
	uint8_t held[ARP_MAXN];          /* held notes, in the order they were pressed */
	uint8_t n;                       /* how many are held */
	uint8_t last;                    /* last note played */
	uint8_t pos;                     /* position in the sequence (PLAY, RAND) */
	int8_t dir;                      /* UPDN: +1 going up, -1 going down */
	uint32_t seed;                   /* RAND generator */
} arp_state_t;

/* What the caller does with a key press or release */
enum arp_action {
	ARP_PASS,                        /* not the arp's business: let the stock OS handle it unchanged */
	ARP_START,                       /* first note: play it and start the stock retrig, as stock */
	ARP_ABSORB,                      /* note joined (or left) the running arp: drop the event, keep the rhythm */
	ARP_STOP                         /* last note released: end the note that is sounding now (arp_state.last),
					    which stops the stock retrig */
};

void arp_init(arp_state_t *s);

/* A key with retrig (RETRIG held or A.ON) pressed on this track. Notes above 127 are ignored (ARP_PASS). */
int arp_note_on(arp_state_t *s, arp_cfg_t cfg, int note);

/* A key released. */
int arp_note_off(arp_state_t *s, int note);

/* The OS stopped the retrig by itself (pattern change, track muted...): forget the held notes. */
static inline void arp_forget(arp_state_t *s) { s->n = 0; }

/* At each retrig repeat: the note to play instead of the repeated one. -1 if the arp is not running. */
int arp_next(arp_state_t *s, arp_cfg_t cfg);

/* Notes in one cycle of the sequence (held x octaves) */
static inline int arp_cycle_len(const arp_state_t *s, arp_cfg_t cfg) { return s->n * arp_cfg_octaves(cfg); }

const char *arp_mode_name(int mode);     /* UP, DOWN, UPDN, RAND, PLAY, OFF: the menu values */

#endif
