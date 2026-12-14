/* tx6_replay: run a recording from the Web MIDI monitor (monitor/tx6-midi-monitor.html, "Download CSV") through
 * tx6_map and print what the Model:Samples would do.
 *
 *   tx6_replay recording.csv [--layout mix|perf|off] [--channel 1-16] [--catch] [--invert-faders]
 *
 * CSV: a header line, then time_ms,status,data1,data2,... (decimal); extra columns are ignored.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../src/tx6_map.h"

static const char *ctl_name(int cc)
{
	static char b[32];
	static const char *const row[] = { "fader", "upper knob", "middle knob", "lower knob", "button" };
	static const char *const rest[] = { "encoder", "encoder button", "FX I", "FX II", "shift", "aux", "cue" };

	if (cc >= 1 && cc <= 30)
		snprintf(b, sizeof b, "%s %d", row[(cc - 1) / 6], (cc - 1) % 6 + 1);
	else if (cc >= 31 && cc <= 37)
		return rest[cc - 31];
	else
		snprintf(b, sizeof b, "CC %d", cc);
	return b;
}

int main(int argc, char **argv)
{
	tx6_cfg_t c;
	tx6_state_t s;
	const char *path = 0;
	char line[512];
	FILE *f;
	int i, msgs = 0, acts = 0, passed = 0;

	tx6_cfg_default(&c);
	for (i = 1; i < argc; i++) {
		if (!strcmp(argv[i], "--layout") && i + 1 < argc) {
			i++;
			c.layout = !strcmp(argv[i], "perf") ? TX6_PERF : !strcmp(argv[i], "off") ? TX6_OFF : TX6_MIX;
		} else if (!strcmp(argv[i], "--channel") && i + 1 < argc)
			c.channel = (uint8_t)((atoi(argv[++i]) - 1) & 15);
		else if (!strcmp(argv[i], "--catch"))
			c.pickup = TX6_CATCH;
		else if (!strcmp(argv[i], "--invert-faders"))
			c.invert_faders = 1;
		else
			path = argv[i];
	}
	if (!path) {
		fprintf(stderr, "usage: tx6_replay recording.csv [--layout mix|perf|off] [--channel N] [--catch] "
			"[--invert-faders]\n");
		return 2;
	}
	f = fopen(path, "r");
	if (!f) {
		perror(path);
		return 1;
	}
	tx6_init(&s);
	printf("# layout %s, TX-6 channel %d, pickup %s%s\n", tx6_layout_name(c.layout), c.channel + 1,
	       c.pickup ? "CATCH" : "JUMP", c.invert_faders ? ", faders inverted" : "");
	while (fgets(line, sizeof line, f)) {
		double t;
		int st, d1, d2 = 0, n, k, used;
		tx6_action_t a[4];

		if (sscanf(line, "%lf,%d,%d,%d", &t, &st, &d1, &d2) < 3)
			continue;               /* header, sysex, clock without data... */
		if (st >= 0xf0)
			continue;               /* clock, start/stop: the stock OS's business */
		msgs++;
		n = tx6_map_feed(&s, &c, (uint8_t)st, (uint8_t)d1, (uint8_t)d2, a, 4, &used);
		if (!used) {
			passed++;
			printf("%10.1f  ch%-2d %02X %3d %3d  -> stock OS\n", t, (st & 15) + 1, st & 0xf0, d1, d2);
			continue;
		}
		printf("%10.1f  ch%-2d CC %3d %3d  %-16s", t, (st & 15) + 1, d1, d2, ctl_name(d1));
		if (!n)
			printf(" (no action)");
		for (k = 0; k < n; k++) {
			acts++;
			switch (a[k].act) {
			case TX6_ACT_CC:
				printf(" -> T%d %s = %d", a[k].track + 1, tx6_param_name(a[k].cc), a[k].value);
				break;
			case TX6_ACT_MUTE:
				printf(" -> T%d %s", a[k].track + 1, a[k].value ? "MUTE" : "UNMUTE");
				break;
			case TX6_ACT_TEMPO:
				printf(" -> tempo %+d BPM", a[k].value);
				break;
			case TX6_ACT_PATTERN:
				printf(" -> pattern %+d", a[k].value);
				break;
			case TX6_ACT_PLAYSTOP:
				printf(" -> play/stop");
				break;
			}
		}
		printf("\n");
	}
	fclose(f);
	printf("# %d messages, %d actions, %d passed to the stock OS\n", msgs, acts, passed);
	return 0;
}
