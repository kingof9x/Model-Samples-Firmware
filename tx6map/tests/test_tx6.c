/* Tests for tx6_map */
#include <stdio.h>
#include "../src/tx6_map.h"

static int fails, checks;
#define CHECK(cond, ...) do { checks++; if (!(cond)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); \
	printf(__VA_ARGS__); printf("\n"); } } while (0)

static tx6_state_t s;
static tx6_cfg_t c;
static tx6_action_t a[4];
static int used;

static int feed(int st, int d1, int d2) { return tx6_map_feed(&s, &c, (uint8_t)st, (uint8_t)d1, (uint8_t)d2, a, 4, &used); }

int main(void)
{
	int t, n;

	tx6_cfg_default(&c);
	tx6_init(&s);
	CHECK(c.layout == TX6_MIX && c.channel == 0 && c.pickup == TX6_JUMP, "defaults");

	for (t = 0; t < 6; t++) {
		n = feed(0xb0, 1 + t, 100);
		CHECK(n == 1 && used && a[0].act == TX6_ACT_CC && a[0].track == t && a[0].cc == MS_CC_LEVEL &&
		      a[0].value == 100, "fader %d -> track level", t + 1);
		n = feed(0xb0, 7 + t, 10);
		CHECK(n == 1 && a[0].track == t && a[0].cc == MS_CC_CUTOFF, "upper knob %d -> cutoff", t + 1);
		n = feed(0xb0, 13 + t, 20);
		CHECK(n == 1 && a[0].track == t && a[0].cc == MS_CC_DELAY, "middle knob %d -> delay", t + 1);
		n = feed(0xb0, 19 + t, 30);
		CHECK(n == 1 && a[0].track == t && a[0].cc == MS_CC_REVERB, "lower knob %d -> reverb", t + 1);
	}

	/* buttons toggle mute on press only */
	n = feed(0xb0, 25, 127);
	CHECK(n == 1 && a[0].act == TX6_ACT_MUTE && a[0].track == 0 && a[0].value == 1, "button 1 mutes T1");
	n = feed(0xb0, 25, 0);
	CHECK(n == 0 && used, "release does nothing");
	n = feed(0xb0, 25, 127);
	CHECK(n == 1 && a[0].value == 0, "second press unmutes");
	n = feed(0xb0, 30, 127);
	CHECK(n == 1 && a[0].track == 5, "button 6 -> T6");

	/* encoder, shift */
	n = feed(0xb0, 31, 1);
	CHECK(n == 1 && a[0].act == TX6_ACT_TEMPO && a[0].value == 1, "encoder right: tempo +1");
	n = feed(0xb0, 31, 127);
	CHECK(n == 1 && a[0].act == TX6_ACT_TEMPO && a[0].value == -1, "encoder left: tempo -1");
	feed(0xb0, 35, 127);
	n = feed(0xb0, 31, 1);
	CHECK(n == 1 && a[0].act == TX6_ACT_PATTERN && a[0].value == 1, "shift + encoder: pattern");
	n = feed(0xb0, 3, 64);
	CHECK(n == 1 && a[0].cc == MS_CC_PAN && a[0].track == 2, "shift + fader 3: pan T3");
	feed(0xb0, 35, 0);
	n = feed(0xb0, 3, 64);
	CHECK(n == 1 && a[0].cc == MS_CC_LEVEL, "shift released: level again");
	n = feed(0xb0, 32, 127);
	CHECK(n == 1 && a[0].act == TX6_ACT_PLAYSTOP, "encoder button: play/stop");
	n = feed(0xb0, 33, 127);
	CHECK(n == 0 && used, "FX I reserved and swallowed");

	/* what is not the TX-6's goes to the stock OS */
	n = feed(0xb1, 1, 100);
	CHECK(n == 0 && !used, "other channel passes");
	n = feed(0xb0, 74, 100);
	CHECK(n == 0 && !used, "CC above 37 passes");
	n = feed(0x90, 60, 100);
	CHECK(n == 0 && !used, "notes pass");
	c.layout = TX6_OFF;
	n = feed(0xb0, 1, 100);
	CHECK(n == 0 && !used, "layout OFF passes everything");
	c.layout = TX6_PERF;
	n = feed(0xb0, 7, 64);
	CHECK(n == 1 && a[0].cc == MS_CC_PITCH, "PERF: upper knob -> pitch");

	/* fader inversion */
	c.layout = TX6_MIX;
	c.invert_faders = 1;
	n = feed(0xb0, 2, 127);
	CHECK(n == 1 && a[0].value == 0, "inverted fader: 127 -> 0");
	c.invert_faders = 0;

	/* CATCH */
	tx6_init(&s);
	c.pickup = TX6_CATCH;
	tx6_set_current(&s, 0, MS_CC_CUTOFF, 80);
	CHECK(feed(0xb0, 7, 10) == 0, "catch: far below, nothing");
	CHECK(feed(0xb0, 7, 50) == 0, "catch: still below");
	n = feed(0xb0, 7, 85);
	CHECK(n == 1 && a[0].value == 85, "catch: passed 80, takes over");
	n = feed(0xb0, 7, 20);
	CHECK(n == 1 && a[0].value == 20, "caught: follows");
	tx6_set_current(&s, 0, MS_CC_CUTOFF, 100);
	n = feed(0xb0, 7, 99);
	CHECK(n == 1, "catch: within 2 of the value");
	n = feed(0xb0, 8, 3);
	CHECK(n == 1, "catch: unknown value jumps");

	/* channel setting */
	tx6_init(&s);
	c.pickup = TX6_JUMP;
	c.channel = 9;
	CHECK(feed(0xb0, 1, 5) == 0 && !used, "channel 10 set: channel 1 passes");
	CHECK(feed(0xb9, 1, 5) == 1, "channel 10 mapped");

	printf("%s: %d checks, %d failed\n", fails ? "FAIL" : "OK", checks, fails);
	return fails != 0;
}
