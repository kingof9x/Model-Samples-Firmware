/* fname_tempo.c: see fname_tempo.h. MIT License. */
#include "fname_tempo.h"

static int lc(int c) { return (c >= 'A' && c <= 'Z') ? c + 32 : c; }
static int is_digit(int c) { return c >= '0' && c <= '9'; }
static int is_alpha(int c) { c = lc(c); return c >= 'a' && c <= 'z'; }
static int is_alnum(int c) { return is_digit(c) || is_alpha(c); }
static int is_sep(int c) { return c == ' ' || c == '_' || c == '-'; }

/* Case-insensitive prefix match of word w at s; the match must not run on
 * into more letters ("bars" must not match "barsoom"). Returns its length. */
static int word_at(const char *s, const char *w)
{
    int n = 0;
    while (w[n]) {
        if (lc((unsigned char)s[n]) != w[n]) return 0;
        n++;
    }
    return is_alpha((unsigned char)s[n]) ? 0 : n;
}

/* "bpm" immediately before position i, optionally with one separator. */
static int bpm_before(const char *name, int i)
{
    int k = i;
    if (k > 0 && is_sep((unsigned char)name[k - 1])) k--;
    if (k < 3) return 0;
    if (lc(name[k - 3]) != 'b' || lc(name[k - 2]) != 'p' || lc(name[k - 1]) != 'm')
        return 0;
    return k == 3 || !is_alpha((unsigned char)name[k - 4]);
}

int ft_parse_name(const char *name, ft_tags_t *t)
{
    int i = 0, found = 0;
    t->bpm_x10 = t->bars_x4 = t->bare_x10 = 0;
    if (!name) return 0;

    while (name[i]) {
        int c = (unsigned char)name[i];
        if (!is_digit(c)) { i++; continue; }

        /* A number: digits, then an optional single decimal digit. */
        int start = i;
        uint32_t v = 0;      /* value in tenths */
        int big = 0;
        while (is_digit((unsigned char)name[i])) {
            v = v * 10 + (uint32_t)(name[i] - '0');
            if (v > 100000) big = 1;
            i++;
        }
        v *= 10;
        int has_dec = 0;
        if (name[i] == '.' && is_digit((unsigned char)name[i + 1])) {
            v += (uint32_t)(name[i + 1] - '0');
            i += 2;
            has_dec = 1;
            while (is_digit((unsigned char)name[i])) i++;  /* ignore extra digits */
        }
        if (big) continue;

        /* What follows: optional separator then a unit word. */
        int j = i;
        if (is_sep((unsigned char)name[j])) j++;
        int n;
        if ((n = word_at(name + j, "bpm")) != 0) {
            if (v >= 200 && v <= 9990 && !t->bpm_x10) { t->bpm_x10 = (uint16_t)v; found = 1; }
            i = j + n;
            continue;
        }
        if ((n = word_at(name + j, "bars")) || (n = word_at(name + j, "bar")) ||
            (n = word_at(name + j, "br"))) {
            /* v is tenths of a bar; store quarter bars. */
            uint32_t q = (v * 4 + 5) / 10;
            if (q >= 1 && q <= 256 && !t->bars_x4) { t->bars_x4 = (uint16_t)q; found = 1; }
            i = j + n;
            continue;
        }
        if ((n = word_at(name + j, "beats")) || (n = word_at(name + j, "beat"))) {
            uint32_t q = (v + 5) / 10;
            if (q >= 1 && q <= 256 && !has_dec && !t->bars_x4) { t->bars_x4 = (uint16_t)q; found = 1; }
            i = j + n;
            continue;
        }
        if (bpm_before(name, start)) {
            if (v >= 200 && v <= 9990 && !t->bpm_x10) { t->bpm_x10 = (uint16_t)v; found = 1; }
            continue;
        }
        /* Bare number, delimited on both sides (not "brk01", not "909kick"). */
        int prev = start > 0 ? (unsigned char)name[start - 1] : 0;
        int next = (unsigned char)name[i];
        if (!is_alnum(prev) && !is_alpha(next) && v >= 600 && v <= 2500 &&
            !t->bare_x10) {
            t->bare_x10 = (uint16_t)v;
            found = 1;
        }
    }
    return found;
}

/* Sixteenths for a file of `frames` at tempo bpm_x10, in thousandths. */
static uint32_t len16_milli(uint32_t frames, uint32_t sr, uint32_t bpm_x10)
{
    /* sixteenths = frames / sr * bpm / 60 * 4 = frames * bpm_x10 / (150 * sr) */
    uint64_t num = (uint64_t)frames * bpm_x10 * 1000u;
    uint64_t den = (uint64_t)150u * sr;
    return (uint32_t)((num + den / 2) / den);
}

/* Tempo (tenths) that makes `frames` last len16 sixteenths. */
static uint32_t bpm_for(uint32_t frames, uint32_t sr, uint32_t len16)
{
    uint64_t num = (uint64_t)len16 * 150u * sr;
    return (uint32_t)((num + frames / 2) / frames);
}

/* Ratio of two positive numbers, >= 1000, in thousandths. */
static uint32_t ratio_milli(uint32_t a, uint32_t b)
{
    if (a < b) { uint32_t t = a; a = b; b = t; }
    return (uint32_t)(((uint64_t)a * 1000u + b / 2) / b);
}

static uint16_t clamp_len16(uint32_t v)
{
    if (v < 1) return 1;
    if (v > 256) return 256;   /* 16 bars */
    return (uint16_t)v;
}

static const uint16_t k_guess_len16[] = { 16, 32, 64, 128, 256 }; /* 1,2,4,8,16 bars */

void ft_resolve(const ft_tags_t *t, uint32_t frames, uint32_t sr,
                uint16_t proj_bpm_x10, ft_result_t *r)
{
    r->bpm_x10 = 0; r->len16 = 0;
    r->bpm_from = r->len_from = FT_NONE;
    r->err_pm = 0;
    if (!frames || !sr) return;

    uint32_t bpm = t->bpm_x10;
    uint8_t bpm_from = bpm ? FT_NAME : FT_NONE;

    /* A bare number counts as a tempo only if it makes the file a clean
     * 1/2, 1, 2, 4, 8 or 16 bars long (within 2%), or matches the bar tag. */
    if (!bpm && t->bare_x10) {
        uint32_t m = len16_milli(frames, sr, t->bare_x10);
        int ok = 0;
        if (t->bars_x4) {
            ok = ratio_milli(m, (uint32_t)t->bars_x4 * 4000u) <= 1020;
        } else {
            static const uint16_t cand[] = { 8, 16, 32, 64, 128, 256 };
            for (unsigned k = 0; k < sizeof cand / sizeof cand[0]; k++)
                if (ratio_milli(m, (uint32_t)cand[k] * 1000u) <= 1020) ok = 1;
        }
        if (ok) { bpm = t->bare_x10; bpm_from = FT_BARE; }
    }

    if (bpm && t->bars_x4) {
        /* Both known. The tags win; report how well the file length agrees. */
        uint32_t want = (uint32_t)t->bars_x4 * 4u;
        uint32_t m = len16_milli(frames, sr, bpm);
        int32_t e = (int32_t)(((int64_t)m - (int64_t)want * 1000) / (int64_t)want);
        r->bpm_x10 = (uint16_t)bpm; r->bpm_from = bpm_from;
        r->len16 = clamp_len16(want); r->len_from = FT_NAME;
        r->err_pm = (int16_t)(e > 32767 ? 32767 : e < -32767 ? -32767 : e);
        return;
    }
    if (bpm) {
        /* Tempo only: Len = frames / sr * bpm / 60 * 4, to the nearest 16th. */
        r->bpm_x10 = (uint16_t)bpm; r->bpm_from = bpm_from;
        r->len16 = clamp_len16((len16_milli(frames, sr, bpm) + 500) / 1000);
        r->len_from = FT_DERIVED;
        return;
    }
    if (t->bars_x4) {
        /* Bars only: tempo follows from the length. */
        r->len16 = clamp_len16((uint32_t)t->bars_x4 * 4u); r->len_from = FT_NAME;
        r->bpm_x10 = (uint16_t)bpm_for(frames, sr, r->len16); r->bpm_from = FT_DERIVED;
        return;
    }

    /* Nothing tagged: assume 1, 2, 4, 8 or 16 bars and take the one whose
     * implied tempo is closest to the project tempo (half/double time is
     * ambiguous here, which is why a tag always wins). */
    uint32_t proj = proj_bpm_x10 ? proj_bpm_x10 : 1200;
    uint32_t best = 0xFFFFFFFFu;
    for (unsigned k = 0; k < sizeof k_guess_len16 / sizeof k_guess_len16[0]; k++) {
        uint32_t b = bpm_for(frames, sr, k_guess_len16[k]);
        if (b < 300 || b > 3000) continue;          /* M:S tempo range 30..300 */
        uint32_t d = ratio_milli(b, proj);
        if (d < best) { best = d; r->len16 = k_guess_len16[k]; r->bpm_x10 = (uint16_t)b; }
    }
    if (r->len16) { r->len_from = FT_GUESS; r->bpm_from = FT_GUESS; }
}

void ft_from_name(const char *name, uint32_t frames, uint32_t sr,
                  uint16_t proj_bpm_x10, ft_result_t *res)
{
    ft_tags_t t;
    ft_parse_name(name, &t);
    ft_resolve(&t, frames, sr, proj_bpm_x10, res);
}
