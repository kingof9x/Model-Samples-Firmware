/* arp_sim: play an arp script through arp_core on a PC, print the notes and render a WAV.
 *
 *   arp_sim script.txt [-o out.wav] [-q]
 *
 * Script format (one command per line, # starts a comment):
 *   bpm 120            tempo (default 120)
 *   rate 1/16          retrig rate RTE: 1/1 1/2 1/3 1/4 1/5 1/6 1/8 1/10 1/12 1/16 1/20 1/24 1/32 1/40 1/48 1/64 1/80
 *   mode up            ARP: up down updn rand play off
 *   oct 2              OCT: 1 to 4
 *   <step> on 60 64    press notes at <step> (16th steps from the start, decimals allowed)
 *   <step> off 60      release notes
 *   <step> mode down   change a setting while playing (also rate, oct)
 *   end 32             stop at this step (default: 4 steps after the last event)
 *
 * Timing model: the stock retrig plays the first note at the key press, then repeats every RTE. Each repeat plays
 * arp_next(). With ARP OFF it is the stock retrig: the last note pressed repeats, and releasing that note stops
 * it (releasing another key does nothing). On the Model:Samples the OS keeps its own retrig phase; this harness starts it at the press. The
 * synth is a plain decaying saw, only there so you can hear the order and rhythm.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "../src/arp_core.h"

#define SR 44100
#define MAXEV 1024

static const int RATES[] = { 1, 2, 3, 4, 5, 6, 8, 10, 12, 16, 20, 24, 32, 40, 48, 64, 80 }; /* RTE 1/x, x */

typedef struct { double step; int kind; int a; } ev_t;   /* kind: 0 on, 1 off, 2 mode, 3 oct, 4 rate */
typedef struct { double t; int note; } hit_t;

static ev_t ev[MAXEV];
static int nev;
static hit_t hits[100000];
static int nhits;

static int parse_mode(const char *s)
{
	static const char *const n[] = { "up", "down", "updn", "rand", "play", "off" };
	int i;

	for (i = 0; i < ARP_MODE_COUNT; i++)
		if (!strcmp(s, n[i]))
			return i;
	fprintf(stderr, "unknown mode %s\n", s);
	exit(2);
}

static int parse_rate(const char *s)
{
	unsigned i;
	int d;

	if (sscanf(s, "1/%d", &d) == 1)
		for (i = 0; i < sizeof RATES / sizeof *RATES; i++)
			if (RATES[i] == d)
				return d;
	fprintf(stderr, "unknown rate %s (RTE values: 1/1 to 1/80)\n", s);
	exit(2);
}

static const char *note_name(int n)
{
	static char buf[16];
	static const char *const nm[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };

	snprintf(buf, sizeof buf, "%s%d", nm[n % 12 & 15], (n & 127) / 12 - 1);
	return buf;
}

static int cmp_ev(const void *a, const void *b)
{
	const ev_t *x = a, *y = b;

	return x->step < y->step ? -1 : x->step > y->step;
}

static void put16(FILE *f, int v) { fputc(v & 255, f); fputc(v >> 8 & 255, f); }
static void put32(FILE *f, long v) { put16(f, (int)(v & 0xffff)); put16(f, (int)(v >> 16 & 0xffff)); }

static void render(const char *path, double secs, double gate)
{
	long n = (long)(secs * SR) + SR / 2, i;
	float *buf = calloc((size_t)n, sizeof *buf);
	FILE *f;
	int h;

	for (h = 0; h < nhits; h++) {
		double f0 = 440.0 * pow(2.0, (hits[h].note - 69) / 12.0), end = h + 1 < nhits ? hits[h + 1].t : secs;
		long a = (long)(hits[h].t * SR), b = (long)((hits[h].t + (end - hits[h].t) * gate) * SR), k;
		double ph = 0;

		for (k = a; k < b && k < n; k++) {
			double t = (double)(k - a) / SR, env = exp(-t * 6.0), fade = (b - k) < 64 ? (b - k) / 64.0 : 1;
			buf[k] += (float)((2 * ph - 1) * env * fade * 0.3);
			ph += f0 / SR;
			ph -= floor(ph);
		}
	}
	f = fopen(path, "wb");
	if (!f) {
		perror(path);
		exit(1);
	}
	fwrite("RIFF", 1, 4, f); put32(f, 36 + n * 2); fwrite("WAVEfmt ", 1, 8, f);
	put32(f, 16); put16(f, 1); put16(f, 1); put32(f, SR); put32(f, SR * 2); put16(f, 2); put16(f, 16);
	fwrite("data", 1, 4, f); put32(f, n * 2);
	for (i = 0; i < n; i++) {
		double v = buf[i] * 32767.0;
		put16(f, (int)(v > 32767 ? 32767 : v < -32768 ? -32768 : v) & 0xffff);
	}
	fclose(f);
	free(buf);
}

int main(int argc, char **argv)
{
	const char *script = 0, *out = 0;
	int quiet = 0, i, mode = ARP_UP, octs = 1, rate = 16, running = 0, base = -1;
	double bpm = 120, end = -1, step_s, next = 0, last_ev = 0;
	char line[256];
	FILE *f;
	arp_state_t s;

	for (i = 1; i < argc; i++) {
		if (!strcmp(argv[i], "-o") && i + 1 < argc)
			out = argv[++i];
		else if (!strcmp(argv[i], "-q"))
			quiet = 1;
		else
			script = argv[i];
	}
	if (!script) {
		fprintf(stderr, "usage: arp_sim script.txt [-o out.wav] [-q]\n");
		return 2;
	}
	f = fopen(script, "r");
	if (!f) {
		perror(script);
		return 1;
	}
	while (fgets(line, sizeof line, f)) {
		char *p = strchr(line, '#'), w[16], rest[200];
		double st;

		if (p)
			*p = 0;
		if (sscanf(line, "bpm %lf", &bpm) == 1 || sscanf(line, "end %lf", &end) == 1)
			continue;
		if (sscanf(line, " %15s %199[^\n]", w, rest) == 2 && strtod(w, &p) >= 0 && p != w && !*p) {
			char *tok, cmd[16];
			int off;

			st = atof(w);
			if (sscanf(rest, "%15s %n", cmd, &off) != 1)
				continue;
			for (tok = strtok(rest + off, " \t\r"); tok; tok = strtok(0, " \t\r")) {
				ev_t *e = &ev[nev++];

				e->step = st;
				e->kind = !strcmp(cmd, "on") ? 0 : !strcmp(cmd, "off") ? 1 : !strcmp(cmd, "mode") ? 2
					: !strcmp(cmd, "oct") ? 3 : !strcmp(cmd, "rate") ? 4 : -1;
				if (e->kind < 0) {
					fprintf(stderr, "unknown command %s\n", cmd);
					return 2;
				}
				e->a = e->kind == 2 ? parse_mode(tok) : e->kind == 4 ? parse_rate(tok) : atoi(tok);
				if (st > last_ev)
					last_ev = st;
			}
			continue;
		}
		if (sscanf(line, "mode %15s", w) == 1)
			mode = parse_mode(w);
		else if (sscanf(line, "oct %d", &octs) == 1)
			;
		else if (sscanf(line, "rate %15s", w) == 1)
			rate = parse_rate(w);
	}
	fclose(f);
	qsort(ev, (size_t)nev, sizeof *ev, cmp_ev);
	if (end < 0)
		end = last_ev + 4;
	step_s = 60.0 / bpm / 4;

	if (!quiet)
		printf("# %s: bpm %.1f, rate 1/%d, mode %s, oct %d\n# step    time     note\n", script, bpm, rate,
		       arp_mode_name(mode), octs);
	arp_init(&s);
	i = 0;
	for (;;) {
		double t_ev = i < nev ? ev[i].step : 1e9, t_rep = running ? next : 1e9, now;
		arp_cfg_t cfg = arp_cfg_make(mode, octs);
		int note = -1;

		now = t_ev <= t_rep ? t_ev : t_rep;
		if (now >= end)
			break;
		if (t_ev <= t_rep) {
			ev_t *e = &ev[i++];
			int r;

			switch (e->kind) {
			case 0:
				r = arp_note_on(&s, cfg, e->a);
				if (r == ARP_START || (r == ARP_PASS && e->a <= 127)) {
					note = base = e->a;    /* stock: the pressed note plays and the retrig (re)starts */
					running = 1;
					next = now + 16.0 / rate;
				}
				break;
			case 1:
				r = arp_note_off(&s, e->a);
				if (r == ARP_STOP || (r == ARP_PASS && e->a == base))
					running = 0;
				break;
			case 2: mode = e->a; break;
			case 3: octs = e->a; break;
			case 4: rate = e->a; break;
			}
		} else {
			/* OFF: the stock retrig repeats its kept copy of the note that started it (also when OFF is picked
			 * mid-run, as on Modded Cycles) */
			note = mode == ARP_OFF ? base : arp_next(&s, cfg);
			next += 16.0 / rate;
			if (note < 0)
				running = 0;
		}
		if (note >= 0 && nhits < (int)(sizeof hits / sizeof *hits)) {
			hits[nhits].t = now * step_s;
			hits[nhits++].note = note;
			if (!quiet)
				printf("%7.3f  %6.3fs  %3d %s\n", now, now * step_s, note, note_name(note));
		}
	}
	if (!quiet)
		printf("# %d notes\n", nhits);
	if (out)
		render(out, end * step_s, 0.8);
	return 0;
}
