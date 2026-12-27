# modded-samples

Firmware mods for the Elektron Model:Samples (OS 1.13), aimed at drum and bass loops and acid lines. They build on the
stock OS, so the knobs keep doing what their labels say wherever possible.

**Status: in development.** The sound engines run on a PC so you can hear them. There is no firmware to flash from this
repo yet.

Unofficial, not affiliated with Elektron. This repo contains no Elektron firmware: you will need your own copy of the
[official OS 1.13](https://www.elektron.se/support-downloads/modelsamples). Don't commit it here.

## What's being built

| Mod | What it does | Where |
| --- | --- | --- |
| ACID | A 303-style synth engine you can pick for any track | [#1](https://github.com/kingof9x/Model-Samples-Firmware/pull/1) |
| AUTO stretch | Fits loops to the project tempo, using the BPM and bars in the file name | [#6](https://github.com/kingof9x/Model-Samples-Firmware/pull/6) |
| Chop and Live Chop | Rearranges breaks, either saved with the pattern or while you hold keys | [#5](https://github.com/kingof9x/Model-Samples-Firmware/pull/5) |
| Arp | Arpeggiates held notes, set from the RETRIG SETUP menu | [#3](https://github.com/kingof9x/Model-Samples-Firmware/pull/3) |
| Boot logo and small ports | Startup animation, tempo up to 546 BPM, step record | [#2](https://github.com/kingof9x/Model-Samples-Firmware/pull/2) |

These are designed to sit alongside the existing
[drumkilla mods](https://github.com/drumkilla/elektron-model-tweaks), which already add amp attack, finer sample
editing, stereo samples and 16-channel USB audio. The USB audio mod is also the planned way to send each track to a
teenage engineering TX-6; that is still to be tested.

## Knob manual

[Download the PDF](docs/knob-manual/modded-samples-knob-layouts.pdf). It has one page per knob layout, with changes in
orange. Any knob not listed here works as it does on stock.

| Control | Sample track | ACID track |
| --- | --- | --- |
| SAMPLE START | Same, with finer steps | **Env mod** |
| SAMPLE LENGTH | Same, with finer steps | **Waveform** (saw or square) |
| DECAY | Same | Decay for both filter and amp |
| VOLUME + DIST | Same | Volume, then 303 drive |
| FUNC + DECAY | **Amp attack** | **Amp attack** |

Amp attack and the finer steps come from drumkilla's mods. The ACID layout is planned, and how the high-pass half of
CUTOFF behaves there is still undecided.

![Sample track knob layout](docs/knob-manual/sample-track.png)

![ACID track knob layout](docs/knob-manual/acid-track.png)

## More

- [Developer setup and uninstall](https://github.com/kingof9x/Model-Samples-Firmware/pull/4)
- [Notes on how the stock OS plays voices](https://github.com/kingof9x/Model-Samples-Firmware/pull/8)
