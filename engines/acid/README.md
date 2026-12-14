# ACID sound core

`acid_dsp.h` and `acid_tables.h` are copied unchanged from Modded Cycles' ACID machine
(`tools/machines/acid/`, MIT). The model is Robin Schmidt's Open303 (MIT): the TB_303 filter,
filter envelope and slide, rewritten in fixed point for the ColdFire (no FPU), 48 kHz, 32-sample
blocks. The comments are in French, as upstream.

Interface, per 32-sample block and per voice:

- `acid_reset(&v)`: silence and clear filters.
- `acid_block(&v, &in, out)`: `in` holds note (semitones << 16), tune, cut, res, envmod, decay,
  drive (0..32767), wave (0 saw, 1 square) and trig (0, `ACID_TRIG`, `ACID_SLIDE`). `out` gets
  32 samples, Q31, before the OS amp stage.

Keep these files byte-identical to upstream so fixes can be pulled in; adapt in the Model:Samples
bridge instead (phase B3). Hashes are in THIRD-PARTY-NOTICES.md.
