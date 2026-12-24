# Knob map

One file says which control every mod uses: [`knob-map.toml`](knob-map.toml). The readable table,
[`KNOB-MAP.md`](KNOB-MAP.md), is generated from it.

The checker enforces the project's knob rules and fails the build (the **Knob map check** workflow) when:

- two mods claim the same knob, FUNC + knob layer, key combo, menu item or MIDI input in the same situation
  (engine, view, transport state), unless one says `extends = "<other mod>"`;
- two mods claim the same **FUNC + knob** layer on any engine (a FUNC layer means the same thing everywhere);
- a mod changes a stock control without declaring it (`kind = "new"` where stock already uses that control);
- a knob is remapped other than SAMPLE START / SAMPLE LENGTH, or remapped on the sample engine;
- a name (knob, key, engine, view) is misspelled;
- source code has a `@knobmap <mod-id> <control>` comment the map does not declare;
- `KNOB-MAP.md` was not regenerated after editing the .toml.

Claims marked `verify = true` (stock key combos taken from the Model:Cycles notes, and anything still to test on the
Model:Samples) are listed as warnings until someone checks them on the device and removes the flag.

## Adding or changing a mod's controls

1. Add or edit its `[[mod]]` block in `knob-map.toml`.
2. In the mod's source, put `@knobmap <mod-id> <control>` in a comment next to each hook that handles that control,
   for example `/* @knobmap acid knob:SAMPLE_START */`.
3. Run:

   ```sh
   python knobmap/check_knobmap.py --write
   python -m unittest discover -s knobmap/tests
   ```

Needs Python 3.11 or newer, standard library only. Works the same on Windows (`py knobmap\check_knobmap.py`).

## Open items

- The stock FUNC + knob layers on the Model:Samples are not confirmed (only FUNC + DECAY is known free, because
  drumkilla's attack mod uses it). Check the OS 1.13 manual, then set `stock_func` for each knob.
- Live Chop's key (RETRIG + trig keys in grid view while playing) is proposed, not settled: it must not clash with
  stock RETRIG behaviour, which is marked `verify`.
