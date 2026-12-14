/* Unit tests for the filename tempo parser. Build and run: make -C stretch test */
#include <stdio.h>
#include <string.h>
#include "../src/fname_tempo.h"

#define SR 48000u
/* Frames for `bars` bars at bpm (whole BPM). */
static uint32_t frames_for(double bpm, double bars) { return (uint32_t)(bars * 4 * 60 / bpm * SR + 0.5); }

static int fails = 0, runs = 0;

static void check(const char *name, uint32_t frames, uint16_t proj,
                  uint16_t want_bpm_x10, uint16_t want_len16, int want_bpm_from, int want_len_from)
{
    ft_result_t r;
    ft_from_name(name, frames, SR, proj, &r);
    runs++;
    int ok = r.bpm_x10 == want_bpm_x10 && r.len16 == want_len16 &&
             r.bpm_from == want_bpm_from && r.len_from == want_len_from;
    if (!ok) fails++;
    printf("%s %-36s -> bpm %5.1f (%d) len16 %3u (%d) err %d%s\n", ok ? "ok  " : "FAIL", name,
           r.bpm_x10 / 10.0, r.bpm_from, r.len16, r.len_from, r.err_pm,
           ok ? "" : "   <-- expected different");
}

int main(void)
{
    uint32_t a174_4 = frames_for(174, 4);
    /* Both tags (the pack's naming). */
    check("amen_174bpm_4bar.wav", a174_4, 1200, 1740, 64, FT_NAME, FT_NAME);
    check("brk01-amenish_174bpm_4bar.wav", a174_4, 1200, 1740, 64, FT_NAME, FT_NAME);
    check("acid03_G_135bpm_4bar.wav", frames_for(135, 4), 1200, 1350, 64, FT_NAME, FT_NAME);
    check("AMEN 174 BPM 4 Bars.wav", a174_4, 1200, 1740, 64, FT_NAME, FT_NAME);
    check("Amen_4bars_174BPM.wav", a174_4, 1200, 1740, 64, FT_NAME, FT_NAME);
    check("loop_bpm174_2bar.wav", frames_for(174, 2), 1200, 1740, 32, FT_NAME, FT_NAME);
    check("pad_92.5bpm_8bar.wav", frames_for(92.5, 8), 1200, 925, 128, FT_NAME, FT_NAME);
    check("half_174bpm_0.5bar.wav", frames_for(174, 0.5), 1200, 1740, 8, FT_NAME, FT_NAME);
    check("fill_174bpm_6beats.wav", frames_for(174, 1.5), 1200, 1740, 24, FT_NAME, FT_NAME);
    /* Tempo tag only: Len from the length. */
    check("174bpm_amen.wav", a174_4, 1200, 1740, 64, FT_NAME, FT_DERIVED);
    check("amen_174bpm.wav", frames_for(174, 2), 1200, 1740, 32, FT_NAME, FT_DERIVED);
    check("think-bpm_96.wav", frames_for(96, 1), 1200, 960, 16, FT_NAME, FT_DERIVED);
    /* Bar tag only: tempo from the length. */
    check("roller_4bar.wav", frames_for(170, 4), 1200, 1700, 64, FT_DERIVED, FT_NAME);
    check("roller 2 bars.wav", frames_for(87, 2), 1200, 870, 32, FT_DERIVED, FT_NAME);
    /* Bare number: accepted only if the length agrees. */
    check("amen-174.wav", a174_4, 1200, 1740, 64, FT_BARE, FT_DERIVED);
    check("amen 174 4bar.wav", a174_4, 1200, 1740, 64, FT_BARE, FT_NAME);
    check("kick_909.wav", 20000, 1200, 0, 0, FT_NONE, FT_NONE);  /* 909 out of range, 0.42s fits no bar count at 30..300 */
    check("brk01.wav", frames_for(120, 1), 1200, 1200, 16, FT_GUESS, FT_GUESS); /* "01" is part of a word */
    check("take 100.wav", frames_for(133, 4), 1330, 1330, 64, FT_GUESS, FT_GUESS); /* 100 doesn't fit -> guess */
    /* No tag: guess bar count from the project tempo. */
    check("mystery.wav", a174_4, 1740, 1740, 64, FT_GUESS, FT_GUESS);
    check("mystery.wav", a174_4, 870, 870, 32, FT_GUESS, FT_GUESS);   /* half time: ambiguous, picks 2 bars */
    check("mystery.wav", a174_4, 1200, 870, 32, FT_GUESS, FT_GUESS);  /* 87 is nearer 120 than 174 is */
    /* Not tags. */
    check("snare_v2.wav", 12000, 1200, 0, 0, FT_NONE, FT_NONE);
    check("", 0, 1200, 0, 0, FT_NONE, FT_NONE);

    /* Mismatch report: a 4-bar tag on a file trimmed by 3%. */
    ft_result_t r;
    ft_from_name("amen_174bpm_4bar.wav", (uint32_t)(a174_4 * 0.97), SR, 1200, &r);
    runs++;
    if (r.err_pm > -25 || r.err_pm < -35) { fails++; printf("FAIL mismatch err_pm %d\n", r.err_pm); }
    else printf("ok   trimmed 3%% file reports err_pm %d\n", r.err_pm);

    printf("\n%d/%d passed\n", runs - fails, runs);
    return fails != 0;
}
