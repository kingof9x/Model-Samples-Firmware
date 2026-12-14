# Model-Samples-mods

**modded-samples**: community firmware mods for the Elektron Model:Samples (OS 1.13), built on the
native Model:Samples OS so the stock knobs keep working. Unofficial, not affiliated with Elektron.

> No Elektron firmware is, or ever will be, in this repository. You bring your own official
> `model-samples_OS1.13.syx`. Never commit it.

Plan: [Modded-Samples: Model:Samples firmware mod plan](https://claude.ai/artifact/T77TbH64AYbMyePxiziVVQ)

## Status

| Part | State |
| --- | --- |
| ACID engine (TB-303 style, Open303 model) | B1: sound core + PC renderer. Not on the device yet |
| AUTO time-stretch, CLEAN stretch | Planned (B4) |
| Slice and DnB chop | Planned (B6) |
| Logo, 546 BPM, small ports | Planned (B5) |
| Arp, TX-6 map | Planned (B7) |

## Listen to the ACID engine on a PC

The ACID core is the same fixed-point code that will run on the device. On a PC its
arithmetic is reproduced bit for bit, so the renders are what the device's voice will play
(before the amp stage, which here is a stand-in).

```sh
make render     # needs a C compiler and make
```

WAV files land in `build/renders/`. Every pull request also renders them on GitHub Actions:
download the `acid-renders` artifact from the run. Write your own lines in `patterns/acid/`
(format in [patterns/acid/README.md](patterns/acid/README.md)).

## Layout

```
engines/acid/        ACID sound core (from Modded Cycles, MIT; see THIRD-PARTY-NOTICES.md)
tools/acid-render/   PC renderer and render checks
patterns/acid/       test patterns
```

## License

MIT, see [LICENSE](LICENSE). Third-party code keeps its own license:
[THIRD-PARTY-NOTICES.md](THIRD-PARTY-NOTICES.md).
