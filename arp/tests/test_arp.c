/* Tests for arp_core: the documented note orders, and a differential test against the Modded Cycles original. */
#include <stdio.h>
#include <stdlib.h>
#include "../src/arp_core.h"
#include "mc_reference.h"

static int fails, checks;

#define CHECK(cond, ...) do { checks++; if (!(cond)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); \
	printf(__VA_ARGS__); printf("\n"); } } while (0)

/* Press notes[] in order (the first one starts the arp), then take n repeats. Returns the played sequence, the
 * first note included, in out[]. */
static void run(int mode, int octs, const int *notes, int k, int n, int *out)
{
	arp_state_t s;
	arp_cfg_t c = arp_cfg_make(mode, octs);
	int i;

	arp_init(&s);
	for (i = 0; i < k; i++)
		arp_note_on(&s, c, notes[i]);
	out[0] = notes[0];
	for (i = 1; i < n; i++)
		out[i] = arp_next(&s, c);
}

static void expect(const char *name, int mode, int octs, const int *notes, int k, const int *want, int n)
{
	int got[64], i, ok = 1;

	run(mode, octs, notes, k, n, got);
	for (i = 0; i < n; i++)
		ok &= got[i] == want[i];
	CHECK(ok, "%s", name);
	if (!ok) {
		printf("   got ");
		for (i = 0; i < n; i++)
			printf("%d ", got[i]);
		printf("\n   want ");
		for (i = 0; i < n; i++)
			printf("%d ", want[i]);
		printf("\n");
	}
}

static void orders(void)
{
	static const int c_e[] = { 60, 64 }, cmaj[] = { 60, 64, 67 }, play[] = { 67, 60, 64 };

	{ static const int w[] = { 60, 64, 60, 64, 60 }; expect("UP 2 notes", ARP_UP, 1, c_e, 2, w, 5); }
	{ static const int w[] = { 60, 64, 67, 72, 76, 79, 60, 64 }; expect("UP 3 notes 2 oct", ARP_UP, 2, cmaj, 3, w, 8); }
	/* Modded Cycles notes/32 section 10: DOWN on 2 octaves plays 76, 72, 64, 60 */
	{ static const int w[] = { 60, 76, 72, 64, 60, 76 }; expect("DOWN 2 oct (MC doc)", ARP_DOWN, 2, c_e, 2, w, 6); }
	{ static const int w[] = { 60, 64, 67, 64, 60, 64, 67, 64 }; expect("UPDN no repeated ends", ARP_UPDN, 1, cmaj, 3, w, 8); }
	{ static const int w[] = { 67, 60, 64, 67, 60 }; expect("PLAY order pressed", ARP_PLAY, 1, play, 3, w, 5); }
	{ static const int w[] = { 67, 60, 64, 79, 72, 76, 67 }; expect("PLAY 2 oct", ARP_PLAY, 2, play, 3, w, 7); }
	{ static const int one[] = { 60 }; static const int w[] = { 60, 60, 60 };
	  expect("one note 1 oct = stock retrig", ARP_UP, 1, one, 1, w, 3); }
	{ static const int one[] = { 60 }; static const int w[] = { 60, 72, 84, 96, 60 };
	  expect("one note 4 oct", ARP_UP, 4, one, 1, w, 5); }
	{ static const int hi[] = { 120 }; static const int w[] = { 120, 120, 120 };
	  expect("clamped at 127", ARP_UP, 4, hi, 1, w, 3); }
}

static void rand_never_repeats(void)
{
	arp_state_t s;
	arp_cfg_t c = arp_cfg_make(ARP_RAND, 2);
	int i, prev = 60, v, seen[128] = { 0 }, distinct = 0;

	arp_init(&s);
	arp_note_on(&s, c, 60);
	arp_note_on(&s, c, 63);
	arp_note_on(&s, c, 67);
	for (i = 0; i < 2000; i++) {
		v = arp_next(&s, c);
		CHECK(v != prev, "RAND played %d twice in a row", v);
		if (!seen[v]++)
			distinct++;
		prev = v;
	}
	CHECK(distinct == 6, "RAND reached %d of 6 notes", distinct);
}

static void live_changes(void)
{
	arp_state_t s;
	arp_cfg_t c = arp_cfg_make(ARP_UP, 1);

	arp_init(&s);
	CHECK(arp_note_on(&s, c, 60) == ARP_START, "first note starts the stock retrig");
	CHECK(arp_note_on(&s, c, 64) == ARP_ABSORB, "second note joins without restarting");
	CHECK(arp_note_on(&s, c, 64) == ARP_ABSORB, "same note twice is not added twice");
	CHECK(s.n == 2, "two notes held");
	CHECK(arp_next(&s, c) == 64, "UP goes to 64");
	CHECK(arp_note_on(&s, c, 62) == ARP_ABSORB, "a note added mid-run");
	CHECK(arp_next(&s, c) == 60, "wraps to the lowest");
	CHECK(arp_next(&s, c) == 62, "the added note is in the order");
	CHECK(arp_note_off(&s, 60) == ARP_ABSORB, "releasing one note keeps going");
	CHECK(arp_next(&s, c) == 64, "after 62 comes 64");
	CHECK(arp_next(&s, c) == 62, "60 is gone");
	CHECK(arp_note_off(&s, 99) == ARP_PASS, "a note that is not held passes");
	CHECK(arp_note_off(&s, 62) == ARP_ABSORB, "one left");
	CHECK(arp_note_off(&s, 64) == ARP_STOP, "last release stops");
	CHECK(arp_next(&s, c) == -1, "nothing after stop");
	CHECK(arp_note_on(&s, c, 50) == ARP_START, "a new press starts again");

	/* mode change while notes are held (the menu can be turned during play) */
	arp_note_on(&s, c, 55);                  /* held: 50, 55; last played 50 */
	CHECK(arp_next(&s, arp_cfg_make(ARP_DOWN, 1)) == 55, "switch to DOWN mid-run: wraps to the top");
	CHECK(arp_next(&s, arp_cfg_make(ARP_DOWN, 1)) == 50, "then down");
	CHECK(arp_note_on(&s, arp_cfg_make(ARP_OFF, 1), 57) == ARP_PASS, "OFF passes to the stock retrig");
	CHECK(s.n == 0, "OFF forgets the list");

	/* more than ARP_MAXN notes: the extra ones are dropped, nothing breaks */
	arp_init(&s);
	{
		int i;
		for (i = 0; i < 20; i++)
			arp_note_on(&s, c, 40 + i);
	}
	CHECK(s.n == ARP_MAXN, "held list capped at %d", ARP_MAXN);
}

static void cfg_byte(void)
{
	int m, o;

	CHECK(arp_cfg_mode(0) == ARP_UP && arp_cfg_octaves(0) == 1, "byte 0 = UP, 1 oct (old projects)");
	CHECK(arp_cfg_mode(6) == ARP_UP && arp_cfg_mode(7) == ARP_UP, "mode 6 and 7 read as UP");
	for (m = 0; m < ARP_MODE_COUNT; m++)
		for (o = 1; o <= 4; o++)
			CHECK(arp_cfg_mode(arp_cfg_make(m, o)) == m && arp_cfg_octaves(arp_cfg_make(m, o)) == o,
			      "pack %d %d", m, o);
	CHECK(arp_cfg_make(ARP_UP, 1) == 0, "UP 1 oct packs to 0");
}

/* Same random presses, releases and repeats through arp_core and the Modded Cycles reference: same notes, same
 * decisions. */
static void differential(void)
{
	unsigned r = 12345;
	int round, step, mism = 0;

	for (round = 0; round < 3000; round++) {
		arp_state_t s;
		int cfg = (r = r * 1664525u + 1013904223u) >> 24 & 0x1f;   /* every mode, every octave, 6 and 7 too */
		int held[16], nh = 0;

		arp_init(&s);
		mc_reset();
		for (step = 0; step < 200; step++) {
			unsigned x = (r = r * 1664525u + 1013904223u) >> 16;
			int a, b;

			if (x % 5 == 0 || nh == 0) {                       /* press */
				int note = 30 + (int)(x / 5 % 100);              /* up to 129: above 127 too */
				a = arp_note_on(&s, (arp_cfg_t)cfg, note);
				b = mc_filter(0, 1, note, cfg);
				if (a == ARP_ABSORB ? b != MC_IGNORE : b != MC_PASS)
					mism++;
				if (nh < 16)
					held[nh++] = note;
			} else if (x % 5 == 1) {                           /* release */
				int i = (int)(x / 5 % (unsigned)nh), note = held[i];
				held[i] = held[--nh];
				a = arp_note_off(&s, note);
				b = mc_filter(0, 0, note, cfg);
				if ((a == ARP_PASS) != (b == MC_PASS) || (a == ARP_STOP) != (b == MC_STOP))
					mism++;
			} else {                                           /* retrig repeat */
				a = arp_next(&s, (arp_cfg_t)cfg);
				b = mc_copy(0, cfg);
				if (a != b)
					mism++;
			}
		}
	}
	CHECK(mism == 0, "differential vs Modded Cycles: %d mismatches in 600000 steps", mism);
}

int main(void)
{
	orders();
	rand_never_repeats();
	live_changes();
	cfg_byte();
	differential();
	printf("%s: %d checks, %d failed\n", fails ? "FAIL" : "OK", checks, fails);
	return fails != 0;
}
