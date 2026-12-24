/* PC harness for the Chop engine: reads a scenario, chops a break, writes WAVs.
 *
 *   chop_render scenario.txt outdir [--hard-cuts]
 *
 * Writes outdir/<name>.wav plus, for the checker:
 *   <name>.segs   one line per hit: start sample, source frame, direction, length
 *   <name>.info   key=value facts (tempo, triggers, commit check, live windows)
 * and, when the scenario holds Live Chop presses, <name>-nolive.wav (same pattern, no
 * presses) so the checker can prove Live Chop leaves the pattern untouched.
 *
 * --hard-cuts sets the crossfade to 1 sample: a negative control that must fail the
 * click check, so we know the check can see clicks. */
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "chop.h"

#define MAX_LEN 64
#define MAX_LIVE 16
#define MAX_LOCKS 64

typedef struct {
    char brk[512], name[128];
    int loop_bpm10, bpm10, bars, plen, slices, detect;
    chop_params_t p;
    chop_lock_t locks[MAX_LEN];
    int nlive;
    struct { int step, len, move, rate; } live[MAX_LIVE];
} scenario;

static const char *style_names[] = { "roller", "jungle", "halftime", "glitch", "random" };
static const char *live_names[] = { "roll", "stutter", "reverse", "halftime",
                                    "shuffle", "swap", "fill", "scatter" };
static const char *rate_names[] = { "1", "1/2", "1/4", "1/8", "1/8t", "1/16", "1/32", "1/64" };
static const char *move_names[] = { "-", "swap", "shuffle", "reverse", "stutter",
                                    "ratchet", "halftime", "fill" };
static const char *role_names[] = { "other", "kick", "snare", "hat" };

static int lookup(const char *s, const char **names, int n)
{
    int i;
    for (i = 0; i < n; i++)
        if (!strcmp(s, names[i]))
            return i;
    fprintf(stderr, "unknown name '%s'\n", s);
    exit(1);
}

static int bpm10(const char *s) { return (int)(atof(s) * 10.0 + 0.5); }

static void parse(const char *path, scenario *sc)
{
    FILE *f = fopen(path, "r");
    char line[512], k[64], a[256], b[64], c[64], d[64];
    const char *base;
    int i;
    if (!f) { perror(path); exit(1); }
    memset(sc, 0, sizeof *sc);
    sc->bars = 8; sc->slices = 32; sc->detect = CHOP_DETECT_TRANSIENT;
    sc->p.style = CHOP_STYLE_JUNGLE; sc->p.seed = 1;
    for (i = 0; i < MAX_LEN; i++) sc->locks[i].amount = sc->locks[i].style = CHOP_NO_LOCK;
    base = strrchr(path, '/');
    base = base ? base + 1 : path;
    snprintf(sc->name, sizeof sc->name, "%s", base);
    if (strrchr(sc->name, '.')) *strrchr(sc->name, '.') = 0;
    while (fgets(line, sizeof line, f)) {
        int n;
        if (line[0] == '#' || line[0] == '\n')
            continue;
        n = sscanf(line, "%63s %255s %63s %63s %63s", k, a, b, c, d);
        if (n < 2) continue;
        if (!strcmp(k, "break")) snprintf(sc->brk, sizeof sc->brk, "%s", a);
        else if (!strcmp(k, "loop_bpm")) sc->loop_bpm10 = bpm10(a);
        else if (!strcmp(k, "bpm")) sc->bpm10 = bpm10(a);
        else if (!strcmp(k, "bars")) sc->bars = atoi(a);
        else if (!strcmp(k, "pattern_len")) sc->plen = atoi(a);
        else if (!strcmp(k, "slices")) sc->slices = atoi(a);
        else if (!strcmp(k, "detect")) sc->detect = !strcmp(a, "equal") ? CHOP_DETECT_EQUAL : CHOP_DETECT_TRANSIENT;
        else if (!strcmp(k, "amount")) sc->p.amount = (uint8_t)atoi(a);
        else if (!strcmp(k, "style")) sc->p.style = (uint8_t)lookup(a, style_names, CHOP_STYLE_COUNT);
        else if (!strcmp(k, "seed")) sc->p.seed = (uint16_t)atoi(a);
        else if (!strcmp(k, "fill")) sc->p.fill_every = (uint8_t)atoi(a);
        else if (!strcmp(k, "lock") && n >= 4) {
            int s = atoi(a) - 1;
            if (s < 0 || s >= MAX_LEN) { fprintf(stderr, "lock step out of range\n"); exit(1); }
            if (!strcmp(b, "amount")) sc->locks[s].amount = (uint8_t)atoi(c);
            else sc->locks[s].style = (uint8_t)lookup(c, style_names, CHOP_STYLE_COUNT);
        } else if (!strcmp(k, "live") && n >= 5 && sc->nlive < MAX_LIVE) {
            /* live <bar>.<step> <steps held> <move> <rate> */
            int bar = atoi(a), st = strchr(a, '.') ? atoi(strchr(a, '.') + 1) : 1;
            sc->live[sc->nlive].step = (bar - 1) * 16 + (st - 1);
            sc->live[sc->nlive].len = atoi(b);
            sc->live[sc->nlive].move = lookup(c, live_names, CHOP_LIVE_COUNT);
            sc->live[sc->nlive].rate = lookup(d, rate_names, 8);
            sc->nlive++;
        } else {
            fprintf(stderr, "%s: unknown line: %s", path, line);
            exit(1);
        }
    }
    fclose(f);
    if (!sc->loop_bpm10) {
        const char *t = strstr(sc->brk, "bpm_");
        const char *u = t;
        while (u && u > sc->brk && (isdigit((unsigned char)u[-1]) || u[-1] == '.')) u--;
        if (t) sc->loop_bpm10 = bpm10(u);
    }
    if (!sc->bpm10) sc->bpm10 = sc->loop_bpm10;
}

/* ---- WAV, mono 16-bit 48 kHz only (the Model:Samples' own format) */

static uint32_t rd32(const unsigned char *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }

static int16_t *load_wav(const char *path, uint32_t *frames)
{
    FILE *f = fopen(path, "rb");
    unsigned char h[12], ch[8];
    int ok = 0;
    if (!f) { perror(path); exit(1); }
    if (fread(h, 1, 12, f) != 12 || memcmp(h, "RIFF", 4) || memcmp(h + 8, "WAVE", 4)) {
        fprintf(stderr, "%s: not a WAV file\n", path); exit(1);
    }
    while (fread(ch, 1, 8, f) == 8) {
        uint32_t sz = rd32(ch + 4);
        if (!memcmp(ch, "fmt ", 4)) {
            unsigned char fm[40];
            if (sz > sizeof fm || fread(fm, 1, sz, f) != sz) break;
            if ((fm[0] | fm[1] << 8) != 1 || (fm[2] | fm[3] << 8) != 1 || rd32(fm + 4) != 48000 ||
                (fm[14] | fm[15] << 8) != 16) {
                fprintf(stderr, "%s: need mono 16-bit 48 kHz PCM\n", path); exit(1);
            }
            ok = 1;
        } else if (!memcmp(ch, "data", 4) && ok) {
            int16_t *d = malloc(sz);
            uint32_t i;
            unsigned char *b = (unsigned char *)d;
            if (!d || fread(d, 1, sz, f) != sz) break;
            for (i = 0; i < sz / 2; i++) d[i] = (int16_t)(b[2 * i] | b[2 * i + 1] << 8);
            *frames = sz / 2;
            fclose(f);
            return d;
        } else {
            fseek(f, (long)(sz + (sz & 1)), SEEK_CUR);
        }
    }
    fprintf(stderr, "%s: bad WAV\n", path);
    exit(1);
}

static void put32(FILE *f, uint32_t v) { fputc(v & 255, f); fputc(v >> 8 & 255, f); fputc(v >> 16 & 255, f); fputc(v >> 24, f); }
static void put16(FILE *f, uint32_t v) { fputc(v & 255, f); fputc(v >> 8 & 255, f); }

static void save_wav(const char *path, const int16_t *d, uint32_t n)
{
    FILE *f = fopen(path, "wb");
    uint32_t i;
    if (!f) { perror(path); exit(1); }
    fwrite("RIFF", 1, 4, f); put32(f, 36 + n * 2); fwrite("WAVEfmt ", 1, 8, f);
    put32(f, 16); put16(f, 1); put16(f, 1); put32(f, 48000); put32(f, 96000); put16(f, 2); put16(f, 16);
    fwrite("data", 1, 4, f); put32(f, n * 2);
    for (i = 0; i < n; i++) put16(f, (uint16_t)d[i]);
    fclose(f);
}

/* ---- render */

typedef struct { FILE *f; int layer; } seg_ctx;

/* layer 0 = pattern engine, 1 = Live Chop engine */
static void seg_log(void *ctx, uint32_t t, uint32_t src, int dir, uint32_t len)
{
    seg_ctx *c = ctx;
    if (c->f) fprintf(c->f, "%u %u %d %u %d\n", t, src, dir, len, c->layer);
}

typedef struct { uint32_t press, resume; } live_win;

static uint32_t render(const scenario *sc, const chop_table_t *t, const int16_t *pcm,
                       const chop_step_t *pat, const chop_params_t *p, int use_live,
                       int hard, FILE *segs, int16_t *out, uint32_t cap, chop_engine_t *e,
                       live_win *wins)
{
    chop_live_t live;
    chop_engine_t le;
    seg_ctx c0, c1;
    uint32_t abs, nsteps = (uint32_t)sc->bars * 16, cur = 0;
    uint64_t acc = 0;
    int li;
    memset(&live, 0, sizeof live);
    chop_engine_init(e, t, pcm, (uint16_t)sc->bpm10, (uint16_t)sc->loop_bpm10);
    chop_engine_init(&le, t, pcm, (uint16_t)sc->bpm10, (uint16_t)sc->loop_bpm10);
    if (hard) e->xf = le.xf = 1;
    c0.f = c1.f = segs;
    c0.layer = 0;
    c1.layer = 1;
    e->log = le.log = seg_log;
    e->log_ctx = &c0;
    le.log_ctx = &c1;
    for (abs = 0; abs < nsteps; abs++) {
        uint32_t at = (uint32_t)(acc >> 8);
        chop_play_t play, lplay;
        if (at > cap) at = cap;
        chop_render_mix(e, &le, &live, out + cur, at - cur);
        cur = at;
        if (use_live) {
            for (li = 0; li < sc->nlive; li++) {
                if ((int)abs == sc->live[li].step) {
                    chop_live_press(&live, (uint8_t)sc->live[li].move, (uint8_t)sc->live[li].rate);
                    if (wins) wins[li].press = at;
                }
                if ((int)abs == sc->live[li].step + sc->live[li].len) {
                    chop_live_release(&live);
                    if (wins) wins[li].resume = at;
                }
            }
        }
        chop_sequence_step(e, &le, p, pat, sc->locks, (uint16_t)sc->plen, abs,
                           use_live ? &live : NULL, &play, &lplay);
        chop_engine_trigger(e, &play);
        chop_engine_trigger(&le, &lplay);
        acc += e->step_q8;
    }
    {
        uint32_t end = (uint32_t)(acc >> 8);
        if (end > cap) end = cap;
        chop_render_mix(e, &le, &live, out + cur, end - cur);
        chop_engine_flush_log(e);
        chop_engine_flush_log(&le);
        e->hard_steals += le.hard_steals;
        e->triggers += le.triggers;
        return end;
    }
}

int main(int argc, char **argv)
{
    scenario sc;
    chop_table_t t;
    chop_step_t pat[MAX_LEN], commit[MAX_LEN];
    chop_params_t off;
    chop_engine_t e, stats;
    live_win wins[MAX_LIVE];
    int16_t *pcm, *out, *ref;
    uint32_t frames, cap, n, nref, i;
    int hard = argc > 3 && !strcmp(argv[3], "--hard-cuts");
    char path[1024];
    FILE *segs, *info;

    if (argc < 3) {
        fprintf(stderr, "usage: chop_render scenario.txt outdir [--hard-cuts]\n");
        return 2;
    }
    parse(argv[1], &sc);
    if (hard) strncat(sc.name, "-hardcuts", sizeof sc.name - strlen(sc.name) - 1);
    pcm = load_wav(sc.brk, &frames);
    {
        /* loop length in steps from the file name's bars tag */
        const char *b = strstr(sc.brk, "bar.wav");
        const char *u = b;
        int bars = 0;
        while (u && u > sc.brk && isdigit((unsigned char)u[-1])) u--;
        if (b) bars = atoi(u);
        if (bars <= 0) { fprintf(stderr, "%s: need _<bars>bar in the name\n", sc.brk); return 1; }
        chop_table_build(&t, pcm, frames, (uint16_t)(bars * 16), (uint8_t)sc.slices, (uint8_t)sc.detect);
    }
    if (!sc.plen) sc.plen = t.steps < MAX_LEN ? t.steps : MAX_LEN;
    if (sc.plen > MAX_LEN) sc.plen = MAX_LEN;
    chop_pattern_straight(&t, pat, (uint16_t)sc.plen);

    cap = (uint32_t)((double)sc.bars * 16 * 720000.0 / (sc.bpm10 / 10.0)) + 48000;
    out = calloc(cap, 2);
    ref = calloc(cap, 2);

    snprintf(path, sizeof path, "%s/%s.segs", argv[2], sc.name);
    segs = fopen(path, "w");
    memset(wins, 0, sizeof wins);
    n = render(&sc, &t, pcm, pat, &sc.p, 1, hard, segs, out, cap, &e, wins);
    fclose(segs);
    stats = e;
    snprintf(path, sizeof path, "%s/%s.wav", argv[2], sc.name);
    save_wav(path, out, n);

    snprintf(path, sizeof path, "%s/%s.info", argv[2], sc.name);
    info = fopen(path, "w");
    fprintf(info, "break=%s\nframes=%u\nloop_steps=%u\nloop_bpm10=%d\nbpm10=%d\nnative=%u\n",
            sc.brk, frames, t.steps, sc.loop_bpm10, sc.bpm10, e.native);
    fprintf(info, "step_q8=%u\npattern_len=%d\nbars=%d\nxfade=%d\nslices=%u\n", e.step_q8,
            sc.plen, sc.bars, (int)e.xf, t.count);
    fprintf(info, "triggers=%u\ncontinues=%u\nhard_steals=%u\n", stats.triggers,
            stats.continues, stats.hard_steals);
    fprintf(info, "amount=%u\nstyle=%s\nseed=%u\nfill=%u\n", sc.p.amount,
            style_names[sc.p.style], sc.p.seed, sc.p.fill_every);
    for (i = 0; i < t.count; i++)
        fprintf(info, "slice=%u %u %s %u\n", i, t.start[i], role_names[t.role[i]], t.level[i]);
    for (i = 0; i < (uint32_t)sc.nlive; i++)
        fprintf(info, "live=%u %u %s %s\n", wins[i].press, wins[i].resume,
                live_names[sc.live[i].move], rate_names[sc.live[i].rate]);

    /* Commit: the chop written into the pattern as normal steps must play back the
     * same with Chop switched off. Compared without Live Chop presses. */
    chop_commit(&t, &sc.p, pat, sc.locks, (uint16_t)sc.plen, commit);
    for (i = 0; i < (uint32_t)sc.plen; i++)
        fprintf(info, "commit=%u %s %u %s%s x%u\n", i + 1, commit[i].trig ? "trig" : "-",
                commit[i].slice, move_names[commit[i].move],
                commit[i].flags & CHOP_F_REVERSE ? " rev" : "", commit[i].ratchet);
    if (!hard && sc.p.amount && sc.p.fill_every * 16 <= sc.plen) {
        scenario s2 = sc;
        chop_engine_t e2;
        int same;
        memset(s2.locks, 0xFF, sizeof s2.locks);
        off = sc.p;
        off.amount = 0;
        n = render(&sc, &t, pcm, pat, &sc.p, 0, 0, NULL, ref, cap, &e2, NULL);
        nref = render(&s2, &t, pcm, commit, &off, 0, 0, NULL, out, cap, &e2, NULL);
        same = n == nref && !memcmp(ref, out, n * 2);
        fprintf(info, "commit_equal=%d\n", same);
    }
    if (sc.nlive && !hard) {
        n = render(&sc, &t, pcm, pat, &sc.p, 0, 0, NULL, ref, cap, &e, NULL);
        snprintf(path, sizeof path, "%s/%s-nolive.wav", argv[2], sc.name);
        save_wav(path, ref, n);
    }
    fclose(info);
    printf("%-34s %u slices, %u hits, %u play-through, %u hard steals\n", sc.name, t.count,
           stats.triggers, stats.continues, stats.hard_steals);
    return 0;
}
