/*
 * acid_render: plays a step pattern through the ACID core (engines/acid/acid_dsp.h) on a PC
 * and writes a 48 kHz, 16-bit mono WAV, so the sound can be judged before it goes near the device.
 *
 * The core is the same fixed-point code that will run on the Model:Samples' ColdFire CPU;
 * on a PC its EMAC arithmetic is reproduced bit for bit (see acid_dsp.h), so these renders
 * are what the device's voice will produce before its amp stage.
 *
 * The amp stage here is a stand-in for the OS's own (DECAY and GATE), which differs on the
 * Model:Samples and will be mapped in phase B2. It only shapes volume, never the filter.
 *
 * Usage:  acid_render pattern.txt out.wav
 * Pattern format: see patterns/acid/README.md
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <math.h>
#include "acid_dsp.h"

#define SR 48000
#define BLOCK 32
#define MAX_STEPS 1024

typedef struct {
	int note;  /* MIDI note, -1 = rest */
	int len;   /* length in steps (sixteenths) */
	int slide; /* 1 = glide into this note from the one still sounding */
} step_t;

typedef struct {
	double bpm;
	int cut, res, env, decay, drive, wave, gate, loops;
	step_t steps[MAX_STEPS];
	int nsteps;
} pattern_t;

static int knob(int v) /* 0..127 as on the device -> 0..32767, as the Cycles bridge does (x + (x >> 7)) << 8 */
{
	if (v < 0) v = 0;
	if (v > 127) v = 127;
	v <<= 8;
	return v + (v >> 7);
}

static int parse_note(const char *s)
{
	static const int base[7] = { 9, 11, 0, 2, 4, 5, 7 }; /* A B C D E F G */
	int n, oct;
	char c = (char)toupper((unsigned char)s[0]);
	if (c < 'A' || c > 'G')
		return -2;
	n = base[c - 'A'];
	s++;
	if (*s == '#') { n++; s++; }
	else if (*s == 'b') { n--; s++; }
	if (!isdigit((unsigned char)*s) && *s != '-')
		return -2;
	oct = atoi(s);
	return n + (oct + 1) * 12; /* C4 = 60 */
}

static int load(const char *path, pattern_t *p)
{
	FILE *f = fopen(path, "r");
	char line[256], a[64], b[64], c[64];
	int in_steps = 0, lineno = 0;
	if (!f) { perror(path); return 0; }
	memset(p, 0, sizeof *p);
	p->bpm = 130; p->cut = 40; p->res = 90; p->env = 80; p->decay = 50;
	p->drive = 0; p->wave = 0; p->gate = 1; p->loops = 2;
	while (fgets(line, sizeof line, f)) {
		char *t = line;
		int k;
		lineno++;
		while (isspace((unsigned char)*t)) t++;
		if (*t == '#') continue; /* comment line (a '#' later in a line is a sharp: D#2) */
		k = sscanf(t, "%63s %63s %63s", a, b, c);
		if (k <= 0)
			continue;
		if (!in_steps) {
			if (!strcmp(a, "steps")) { in_steps = 1; continue; }
			if (k < 2) { fprintf(stderr, "%s:%d: missing value\n", path, lineno); return 0; }
			if (!strcmp(a, "bpm")) p->bpm = atof(b);
			else if (!strcmp(a, "cut")) p->cut = atoi(b);
			else if (!strcmp(a, "res")) p->res = atoi(b);
			else if (!strcmp(a, "env")) p->env = atoi(b);
			else if (!strcmp(a, "decay")) p->decay = atoi(b);
			else if (!strcmp(a, "drive")) p->drive = atoi(b);
			else if (!strcmp(a, "wave")) p->wave = !strcmp(b, "square");
			else if (!strcmp(a, "gate")) p->gate = atoi(b) != 0;
			else if (!strcmp(a, "loops")) p->loops = atoi(b);
			else { fprintf(stderr, "%s:%d: unknown setting '%s'\n", path, lineno, a); return 0; }
			continue;
		}
		if (p->nsteps >= MAX_STEPS) { fprintf(stderr, "%s: too many steps\n", path); return 0; }
		{
			step_t *s = &p->steps[p->nsteps++];
			s->len = 1;
			s->slide = 0;
			if (!strcmp(a, ".")) { s->note = -1; continue; }
			s->note = parse_note(a);
			if (s->note < 0) { fprintf(stderr, "%s:%d: bad note '%s'\n", path, lineno, a); return 0; }
			if (k >= 2) {
				if (!strcmp(b, "S")) s->slide = 1; else s->len = atoi(b);
			}
			if (k >= 3 && !strcmp(c, "S")) s->slide = 1;
			if (s->len < 1) s->len = 1;
		}
	}
	fclose(f);
	if (!p->nsteps) { fprintf(stderr, "%s: no steps\n", path); return 0; }
	return 1;
}

static void put16(FILE *f, int v) { fputc(v & 255, f); fputc((v >> 8) & 255, f); }
static void put32(FILE *f, long v) { put16(f, (int)(v & 0xffff)); put16(f, (int)((v >> 16) & 0xffff)); }

int main(int argc, char **argv)
{
	pattern_t *p;
	acid_t voice;
	acid_in_t in;
	double samples_per_step;
	long total_steps, total_blocks, nblk, frames;
	short *pcm;
	double amp = 0, decay_mul, peak = 0;
	long clipped = 0;
	FILE *f;

	if (argc != 3) {
		fprintf(stderr, "usage: %s pattern.txt out.wav\n", argv[0]);
		return 2;
	}
	p = calloc(1, sizeof *p);
	if (!p || !load(argv[1], p))
		return 1;

	samples_per_step = SR * 60.0 / p->bpm / 4.0;
	total_steps = (long)p->nsteps * p->loops;
	total_blocks = (long)(total_steps * samples_per_step / BLOCK) + SR / BLOCK; /* + 1 s tail */
	frames = total_blocks * BLOCK;
	pcm = calloc((size_t)frames, sizeof *pcm);
	if (!pcm) return 1;

	/* amp stand-in: exponential decay from about 50 ms (DECAY 0) to about 3 s (DECAY 127), per block */
	{
		double tau = 0.05 * pow(60.0, p->decay / 127.0);
		decay_mul = exp(-(double)BLOCK / (SR * tau));
	}

	memset(&voice, 0, sizeof voice); /* the device keeps voices in zeroed BSS */
	acid_reset(&voice);
	memset(&in, 0, sizeof in);
	in.cut = knob(p->cut); in.res = knob(p->res); in.envmod = knob(p->env);
	in.decay = knob(p->decay); in.drive = knob(p->drive); in.wave = p->wave;
	in.tune = 0;

	{
		long cur_step = -1;
		double note_end = -1; /* sample index where the current note's gate ends */
		int held = 0;
		for (nblk = 0; nblk < total_blocks; nblk++) {
			long s0 = nblk * BLOCK, s1 = s0 + BLOCK;
			long step = (long)(s1 / samples_per_step); /* step whose start falls in this block, if any */
			s32 out[BLOCK];
			int n;
			in.trig = 0;
			if (step != cur_step && step < total_steps && step * samples_per_step >= s0) {
				const step_t *st = &p->steps[step % p->nsteps];
				cur_step = step;
				if (st->note >= 0) {
					in.note = st->note << 16;
					if (st->slide && held) {
						in.trig = ACID_SLIDE; /* glide, filter envelope and amp keep going */
					} else {
						in.trig = ACID_TRIG;
						amp = 1.0;
					}
					held = 1;
					note_end = (step + st->len) * samples_per_step;
				}
			} else if (step != cur_step) {
				cur_step = step;
			}
			if (held && s0 >= note_end)
				held = 0;
			acid_block(&voice, &in, out);
			for (n = 0; n < BLOCK; n++) {
				double x = (double)out[n] / 2147483648.0 * amp; /* Q31: full scale = 2^31 */
				double a = fabs(x);
				if (a > peak) peak = a;
				if (x > 1.0) { x = 1.0; clipped++; }
				if (x < -1.0) { x = -1.0; clipped++; }
				pcm[s0 + n] = (short)lrint(x * 32767.0);
			}
			if (!(p->gate && held))
				amp *= decay_mul;
		}
	}

	f = fopen(argv[2], "wb");
	if (!f) { perror(argv[2]); return 1; }
	fwrite("RIFF", 1, 4, f); put32(f, 36 + frames * 2); fwrite("WAVE", 1, 4, f);
	fwrite("fmt ", 1, 4, f); put32(f, 16); put16(f, 1); put16(f, 1); put32(f, SR); put32(f, SR * 2);
	put16(f, 2); put16(f, 16);
	fwrite("data", 1, 4, f); put32(f, frames * 2);
	fwrite(pcm, sizeof *pcm, (size_t)frames, f); /* little-endian hosts only, checked in the Makefile test */
	fclose(f);

	printf("%s: %ld steps at %.1f BPM, %.2f s, peak %.1f dBFS%s\n", argv[2], total_steps, p->bpm,
	       (double)frames / SR, peak > 0 ? 20 * log10(peak) : -999.0, clipped ? " (clipped)" : "");
	free(pcm);
	free(p);
	return 0;
}
