/*
 * fname_tempo: read a loop's tempo and length from its file name.
 *
 * AUTO stretch mode for modded-samples. Integer only, no libc, so the same
 * file builds for the Model:Samples (ColdFire, no FPU) and the PC harness.
 *
 * Recognised tags (case-insensitive, anywhere in the name):
 *   174bpm  174 bpm  174_bpm  174.5bpm  bpm174  bpm_174      -> tempo
 *   4bar  4bars  4 bars  4_bar  4br                          -> length in bars
 *   a bare number 60..250 between separators (amen-174.wav)  -> weak tempo,
 *       used only when it gives a whole number of beats for the file length
 *
 * MIT License, see ../LICENSE.
 */
#ifndef FNAME_TEMPO_H
#define FNAME_TEMPO_H

#include <stdint.h>

/* Where a value came from. */
enum {
    FT_NONE = 0,  /* unknown */
    FT_NAME,      /* tagged in the file name (174bpm, 4bar) */
    FT_BARE,      /* bare number in the file name, confirmed by the length */
    FT_DERIVED,   /* computed from the other tag and the file length */
    FT_GUESS      /* no tag: guessed from the project tempo */
};

typedef struct {
    uint16_t bpm_x10;   /* tempo in tenths of a BPM, 0 = none */
    uint16_t bars_x4;   /* length in quarter bars (= beats in 4/4), 0 = none */
    uint16_t bare_x10;  /* bare number candidate in tenths, 0 = none */
} ft_tags_t;

typedef struct {
    uint16_t bpm_x10;   /* source tempo, tenths of a BPM */
    uint16_t len16;     /* length in sixteenths at that tempo (drumkilla "Len") */
    uint8_t  bpm_from;  /* FT_* */
    uint8_t  len_from;  /* FT_* */
    int16_t  err_pm;    /* length mismatch in per mille when both tags were given
                           (file frames vs tags); large values mean a trimmed or
                           mislabelled file. 0 otherwise. */
} ft_result_t;

/* Pass 1: scan the name. Returns non-zero if any tag was found. */
int ft_parse_name(const char *name, ft_tags_t *tags);

/* Pass 2: combine tags with the file length and the project tempo.
 * frames: sample length in frames, sr: sample rate (48000 on the M:S),
 * proj_bpm_x10: the project tempo, used only for the no-tag guess. */
void ft_resolve(const ft_tags_t *tags, uint32_t frames, uint32_t sr,
                uint16_t proj_bpm_x10, ft_result_t *res);

/* Both passes in one call. */
void ft_from_name(const char *name, uint32_t frames, uint32_t sr,
                  uint16_t proj_bpm_x10, ft_result_t *res);

#endif
