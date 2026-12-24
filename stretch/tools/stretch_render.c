/*
 * stretch_render: PC harness for the modded-samples AUTO stretch.
 *
 * Plays a loop the way the Model:Samples would in AUTO mode: tempo and length
 * from the file name, one trig every Len sixteenths, rendered in 32-frame
 * blocks at the project tempo (optionally ramping), and writes a mono WAV plus
 * a JSON line with the facts the analyser needs.
 *
 *   stretch_render in.wav out.wav --algo clean --tempo 140 [--tempo-end 180]
 *        [--loops 2] [--cyc N] [--search N] [--decim N] [--match N] [--xfade N]
 *        [--pitch SEMITONES] [--name NAME] [--free]
 *
 * --free  one trig at the start with the source looping (LOOP on), instead of
 *         a trig every Len sixteenths.
 * MIT License.
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "../src/fname_tempo.h"
#include "../src/stretch.h"
#include "wavio.h"

#define BLOCK 32
#define MAX_TRIGS 256

static double now_s(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (double)t.tv_sec + t.tv_nsec * 1e-9;
}

static const char *base_name(const char *p)
{
    const char *b = strrchr(p, '/');
    return b ? b + 1 : p;
}

int main(int argc, char **argv)
{
    if (argc < 3) {
        fprintf(stderr, "usage: %s in.wav out.wav [--algo std|akai|clean] [--tempo BPM] ...\n", argv[0]);
        return 2;
    }
    const char *in = argv[1], *outp = argv[2], *name = NULL;
    int algo = ST_CLEAN, free_run = 0;
    double tempo = 120, tempo_end = -1, pitch_st = 0;
    int loops = 2, cyc = -1, search = -1, decim = -1, match = -1, xfade = -1;
    for (int i = 3; i < argc; i++) {
        const char *a = argv[i], *v = i + 1 < argc ? argv[i + 1] : "";
        if (!strcmp(a, "--algo")) { algo = !strcmp(v, "std") ? ST_STD : !strcmp(v, "akai") ? ST_AKAI : ST_CLEAN; i++; }
        else if (!strcmp(a, "--tempo")) { tempo = atof(v); i++; }
        else if (!strcmp(a, "--tempo-end")) { tempo_end = atof(v); i++; }
        else if (!strcmp(a, "--loops")) { loops = atoi(v); i++; }
        else if (!strcmp(a, "--cyc")) { cyc = atoi(v); i++; }
        else if (!strcmp(a, "--search")) { search = atoi(v); i++; }
        else if (!strcmp(a, "--decim")) { decim = atoi(v); i++; }
        else if (!strcmp(a, "--match")) { match = atoi(v); i++; }
        else if (!strcmp(a, "--xfade")) { xfade = atoi(v); i++; }
        else if (!strcmp(a, "--pitch")) { pitch_st = atof(v); i++; }
        else if (!strcmp(a, "--name")) { name = v; i++; }
        else if (!strcmp(a, "--free")) { free_run = 1; }
        else { fprintf(stderr, "unknown option %s\n", a); return 2; }
    }
    if (tempo_end < 0) tempo_end = tempo;

    uint32_t frames = 0, sr = 48000;
    int16_t *pcm = wav_read(in, &frames, &sr);
    if (!pcm) { fprintf(stderr, "can't read %s (PCM 16/24-bit WAV only)\n", in); return 1; }

    /* AUTO: tempo and Len from the file name. */
    ft_result_t tag;
    ft_from_name(name ? name : base_name(in), frames, sr, (uint16_t)(tempo * 10 + 0.5), &tag);
    if (!tag.len16) { fprintf(stderr, "%s: no tempo found and no guess possible\n", in); return 1; }

    st_src_t src = { pcm, frames, 1 };
    st_voice_t v;
    memset(&v, 0, sizeof v);
    st_defaults(&v, algo);
    if (cyc > 0) v.cyc = (uint16_t)cyc;
    if (search >= 0) v.search = (uint16_t)search;
    if (decim > 0) v.decim = (uint8_t)decim;
    if (match >= 0) v.match = (uint16_t)match;
    if (xfade >= 0) v.xfade = (uint16_t)xfade;
    v.pitch_q16 = (uint32_t)(65536.0 * pow(2.0, pitch_st / 12.0) + 0.5);

    /* Total length: `loops` times Len sixteenths, at a tempo that may ramp. */
    const uint64_t one16 = (uint64_t)1 << 32;
    const uint64_t total = (uint64_t)loops * tag.len16 * one16;
    const uint64_t period = (uint64_t)tag.len16 * one16;
    /* Upper bound on frames: slowest tempo. */
    double slow = tempo < tempo_end ? tempo : tempo_end;
    uint32_t cap = (uint32_t)((double)loops * tag.len16 * 15.0 / slow * sr) + 4 * BLOCK;
    int16_t *out = calloc(cap, sizeof(int16_t));

    uint64_t gseq = 0;            /* global sequencer position, sixteenths Q32 */
    uint32_t pos = 0, trigs[MAX_TRIGS], ntrig = 0;
    uint64_t hops = 0, cand = 0, points = 0, sum_dev = 0, n_dev = 0;
    uint32_t max_dev = 0;
    double t_render = 0;

    while (gseq < total && pos < cap) {
        /* Trig on step 1 of every Len (or once, in --free mode). */
        if ((free_run && gseq == 0) || (!free_run && gseq % period == 0)) {
            if (ntrig) {
                hops += v.n_hops; cand += v.n_cand; points += v.n_points;
                if (v.max_dev > max_dev) max_dev = v.max_dev;
                sum_dev += v.sum_dev; n_dev += v.n_hops ? v.n_hops - 1 : 0;
            }
            if (ntrig < MAX_TRIGS) trigs[ntrig++] = pos;
            st_trig(&v, &src, tag.len16);
        }
        /* Tempo for this block: linear ramp over the whole render. */
        double frac = (double)gseq / (double)total;
        double bpm = tempo + (tempo_end - tempo) * frac;
        uint32_t dseq = st_dseq_q32((uint32_t)(bpm * 10 + 0.5), sr);
        /* Stop the block exactly at the next trig, as the sequencer would. */
        uint64_t next = free_run ? total : (gseq / period + 1) * period;
        uint64_t need = (next - gseq + dseq - 1) / dseq;
        uint32_t n = need < BLOCK ? (uint32_t)need : BLOCK;
        if (pos + n > cap) n = cap - pos;
        double t0 = now_s();
        st_render(&v, &src, out + pos, n, dseq);
        t_render += now_s() - t0;
        /* Keep the harness's clock identical to the voice's. */
        gseq += (uint64_t)dseq * n;
        if (!free_run && gseq > next) gseq = next;   /* < 1 frame of rounding */
        pos += n;
    }
    hops += v.n_hops; cand += v.n_cand; points += v.n_points;
    if (v.max_dev > max_dev) max_dev = v.max_dev;
    sum_dev += v.sum_dev; n_dev += v.n_hops ? v.n_hops - 1 : 0;

    wav_write(outp, out, pos, sr);

    static const char *an[] = { "std", "akai", "clean" };
    double expect = (double)loops * tag.len16 * 15.0 * sr;   /* frames at constant tempo */
    printf("{\"in\":\"%s\",\"out\":\"%s\",\"algo\":\"%s\",\"src_bpm\":%.1f,\"bpm_from\":%d,"
           "\"len16\":%u,\"len_from\":%d,\"err_pm\":%d,\"tempo\":%.2f,\"tempo_end\":%.2f,"
           "\"pitch_st\":%.2f,\"cyc\":%u,\"search\":%u,\"decim\":%u,\"xfade\":%u,\"free\":%d,"
           "\"src_frames\":%u,\"frames\":%u,\"expect_frames\":%.1f,\"sr\":%u,"
           "\"hops\":%llu,\"cand_per_hop\":%.2f,\"points_per_frame\":%.2f,"
           "\"max_dev_ms\":%.2f,\"mean_dev_ms\":%.2f,\"host_ns_per_frame\":%.1f,\"trigs\":[",
           base_name(in), base_name(outp), an[v.algo > 2 ? 0 : algo], tag.bpm_x10 / 10.0, tag.bpm_from,
           tag.len16, tag.len_from, tag.err_pm, tempo, tempo_end, pitch_st, v.cyc, v.search,
           v.decim, v.xfade, free_run, frames, pos, tempo == tempo_end ? expect / tempo : -1.0, sr,
           (unsigned long long)hops, hops ? (double)cand / hops : 0, pos ? (double)points / pos : 0,
           max_dev * 1000.0 / sr, n_dev ? sum_dev * 1000.0 / sr / n_dev : 0,
           pos ? t_render * 1e9 / pos : 0);
    for (uint32_t i = 0; i < ntrig; i++) printf("%s%u", i ? "," : "", trigs[i]);
    printf("]}\n");
    free(out); free(pcm);
    return 0;
}
