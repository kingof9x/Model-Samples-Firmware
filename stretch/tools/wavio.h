/* Minimal WAV read/write for the PC harness: PCM 16/24-bit in, mono 16-bit out.
 * Stereo input is mixed to mono. MIT License. */
#ifndef WAVIO_H
#define WAVIO_H
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint32_t rd_u32(const uint8_t *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }
static uint16_t rd_u16(const uint8_t *p) { return (uint16_t)(p[0] | p[1] << 8); }

/* Returns malloc'd mono int16 samples, or NULL. */
static int16_t *wav_read(const char *path, uint32_t *frames, uint32_t *sr)
{
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    uint8_t *b = malloc((size_t)n);
    if (!b || fread(b, 1, (size_t)n, f) != (size_t)n) { fclose(f); free(b); return NULL; }
    fclose(f);
    if (n < 12 || memcmp(b, "RIFF", 4) || memcmp(b + 8, "WAVE", 4)) { free(b); return NULL; }
    uint16_t ch = 0, bits = 0, fmt = 0;
    const uint8_t *data = NULL;
    uint32_t dlen = 0;
    long p = 12;
    while (p + 8 <= n) {
        uint32_t cl = rd_u32(b + p + 4);
        if (!memcmp(b + p, "fmt ", 4)) {
            fmt = rd_u16(b + p + 8); ch = rd_u16(b + p + 10);
            *sr = rd_u32(b + p + 12); bits = rd_u16(b + p + 22);
        } else if (!memcmp(b + p, "data", 4)) {
            data = b + p + 8;
            dlen = cl;
            if (p + 8 + (long)dlen > n) dlen = (uint32_t)(n - p - 8);
        }
        p += 8 + cl + (cl & 1);
    }
    if (!data || !ch || (fmt != 1 && fmt != 0xFFFE) || (bits != 16 && bits != 24)) { free(b); return NULL; }
    uint32_t bpf = ch * (bits / 8u);
    *frames = dlen / bpf;
    int16_t *out = malloc(*frames * sizeof(int16_t) + 2);
    for (uint32_t i = 0; i < *frames; i++) {
        int32_t acc = 0;
        for (uint32_t c = 0; c < ch; c++) {
            const uint8_t *q = data + i * bpf + c * (bits / 8u);
            int32_t v = bits == 16 ? (int16_t)rd_u16(q) : ((int32_t)((uint32_t)q[0] << 8 | (uint32_t)q[1] << 16 | (uint32_t)q[2] << 24) >> 16);
            acc += v;
        }
        out[i] = (int16_t)(acc / (int32_t)ch);
    }
    free(b);
    return out;
}

static void wr_u32(FILE *f, uint32_t v) { uint8_t b[4] = { (uint8_t)v, (uint8_t)(v >> 8), (uint8_t)(v >> 16), (uint8_t)(v >> 24) }; fwrite(b, 1, 4, f); }
static void wr_u16(FILE *f, uint16_t v) { uint8_t b[2] = { (uint8_t)v, (uint8_t)(v >> 8) }; fwrite(b, 1, 2, f); }

static int wav_write(const char *path, const int16_t *x, uint32_t frames, uint32_t sr)
{
    FILE *f = fopen(path, "wb");
    if (!f) return -1;
    fwrite("RIFF", 1, 4, f); wr_u32(f, 36 + frames * 2); fwrite("WAVE", 1, 4, f);
    fwrite("fmt ", 1, 4, f); wr_u32(f, 16); wr_u16(f, 1); wr_u16(f, 1);
    wr_u32(f, sr); wr_u32(f, sr * 2); wr_u16(f, 2); wr_u16(f, 16);
    fwrite("data", 1, 4, f); wr_u32(f, frames * 2);
    for (uint32_t i = 0; i < frames; i++) wr_u16(f, (uint16_t)x[i]);
    fclose(f);
    return 0;
}
#endif
