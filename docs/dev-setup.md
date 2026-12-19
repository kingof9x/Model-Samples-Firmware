# Dev setup and uninstall

The whole toolchain lives in one place you can delete in one step. Nothing has to be installed
on the machine you use day to day.

## What the toolchain is

Installed by [`tools/workstation/install-toolchain.sh`](../tools/workstation/install-toolchain.sh) into Ubuntu 24.04:

- `gcc-m68k-linux-gnu`, `binutils-m68k-linux-gnu`: the ColdFire (m68k) cross compiler. Build with
  `-mcpu=54418 -ffreestanding`. Firmware functions that return pointers are declared as returning
  `u32` and cast, because this toolchain's ABI returns pointers in `a0` while the OS returns them in `d0`.
- Python venv at `/opt/modded-samples/venv` with `unicorn` and `numpy`, for emulator proofs.
- `build-essential`, `git`, `ripgrep`, `nodejs` (web-flasher checks only).

## Option 1: a container (Linux, macOS, Windows with Docker Desktop)

```sh
tools/workstation/setup.sh       # builds the image, makes ~/modded-samples-firmware, writes ~/.modded-samples/SETUP-LOG.md
~/.modded-samples/shell          # a shell inside, repo at /work, firmware read-only at /firmware
tools/workstation/uninstall.sh   # removes the image, containers, log; asks before deleting the firmware folder and clone
```

VS Code or any dev-container tool can also open the repo directly (`.devcontainer/`).

## Option 2: Windows, its own WSL distro (no Docker needed)

```powershell
powershell -ExecutionPolicy Bypass -File tools\workstation\windows-setup.ps1
wsl -d modded-samples            # the dev shell
powershell -ExecutionPolicy Bypass -File tools\workstation\windows-uninstall.ps1
```

The uninstall removes the `modded-samples` distro (toolchain and clone inside it) with
`wsl --unregister`, then asks about `%USERPROFILE%\modded-samples-firmware`.

Both uninstall scripts refuse to run while the repo has uncommitted or unpushed work.

## Windows apps you install yourself

These are not installed by the scripts. Remove them from Settings > Apps > Installed apps if you
only got them for this project.

| App | Why | Remove |
| --- | --- | --- |
| [Elektron Transfer](https://www.elektron.se/support-downloads/transfer) | backups, sample upload, sending OS files | Settings > Apps > Elektron Transfer > Uninstall |
| [FlexASIO](https://github.com/dechamps/FlexASIO/releases) | multichannel USB audio (A16) in a DAW | Settings > Apps > FlexASIO > Uninstall |
| [Ghidra](https://github.com/NationalSecurityAgency/ghidra/releases) (optional) | reading the firmware | delete its unzipped folder |

## Letting Claude drive an always-on machine

Install the Claude desktop app there, turn on Settings > Claude Code > Remote Control and add the
repo folder. A thread in the project can then run builds, the emulator and tests on that machine.
Flashing stays manual.

## Firmware rule

The stock `.syx` lives only in the firmware folder. `.gitignore` blocks `*.syx` and `firmware/`.
Never commit, upload or paste it.
