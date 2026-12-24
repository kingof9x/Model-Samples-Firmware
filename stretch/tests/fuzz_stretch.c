/* Random-settings smoke test for the stretch voice. Build with
 * -fsanitize=address,undefined (make fuzz): any out-of-bounds read, overflow
 * or runaway loop shows up as a sanitizer error or a timeout.
 * Usage: fuzz_stretch [iterations]  (default 500) */
#include "stretch.h"
#include <stdio.h>
#include <stdlib.h>

int main(int argc, char **argv)
{
    int iters = argc > 1 ? atoi(argv[1]) : 500;
    int16_t out[32];
    srand(7);
    for (int it = 0; it < iters; it++) {
        uint32_t len = 1 + (uint32_t)(rand() % 6000);
        int16_t *p = malloc(len * sizeof *p);
        if (!p) return 1;
        for (uint32_t i = 0; i < len; i++) p[i] = (int16_t)(rand() - RAND_MAX / 2);
        st_src_t s = { p, len, (uint8_t)(rand() & 1) };
        st_voice_t v;
        st_defaults(&v, rand() % 3);
        if (rand() & 1) v.cyc = (uint16_t)(20 + rand() % 4077);
        if (rand() & 1) v.xfade = (uint16_t)(rand() % 300);
        v.pitch_q16 = 32768u + (uint32_t)(rand() % 98304);    /* -12 .. +7 semitones */
        if (v.algo == ST_CLEAN) {
            v.decim = (uint8_t)(1 + rand() % 16);
            v.search = (uint16_t)(rand() % 900);
            v.match = (uint16_t)(rand() % 1024);
        }
        st_trig(&v, &s, (uint32_t)(rand() % 65));
        uint32_t ds = st_dseq_q32(300 + (uint32_t)(rand() % 2500), 48000);
        for (int b = 0; b < 3000; b++)
            st_render(&v, &s, out, 32, ds);
        free(p);
    }
    printf("fuzz: %d random voices, no errors\n", iters);
    return 0;
}
