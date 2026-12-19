# Knob map

Generated from `docs/knob-map.json` by `tools/knobmap/check.py --write`. Edit the JSON, not this file.

## Rules

1. A knob does what its printed label says unless a mod cannot work otherwise.
2. New settings go in Track Setup menus first, then in an unused FUNC + knob layer.
3. Engines that do not play samples remap only SAMPLE START and SAMPLE LENGTH.
4. Performance features use key combinations, not knobs.
5. Every claim is listed here; tools/knobmap/check.py refuses two mods claiming the same control in overlapping contexts.

## Claims

| Control | Where | Does | Mod | Status |
| --- | --- | --- | --- | --- |
| FUNC+DECAY | every track | amp attack | drumkilla/attack | existing |
| LEVEL/DATA(turn, popup open) | tracks playing samples (stock engine) | zoom the sample-edit popup | drumkilla/smpl-edit | existing |
| RETRIG+TRIG 1-16 | tracks playing samples (stock engine) | hold to chop live: keys 1-8 pick the move, 9-16 the rate | live-chop | proposed |
| SAMPLE LENGTH | tracks set to the ACID engine | waveform: saw or square | acid | planned |
| SAMPLE START | tracks set to the ACID engine | env mod | acid | planned |
| TRACK+FUNC | every track | latch mute mode | drumkilla/latching-mute | existing |
| TRIG(hold)+PAGE | every track | preview the held step (sequencer stopped) | drumkilla/trig-preview | existing |
