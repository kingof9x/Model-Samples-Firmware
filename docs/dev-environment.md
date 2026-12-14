# Dev environment

Every build tool for modded-samples lives in one container, so the machine stays clean and one
command removes everything. Nothing here flashes a device or downloads Elektron firmware.

## What's in the container

Defined in [.devcontainer/Dockerfile](../.devcontainer/Dockerfile), Ubuntu 24.04:

| Tool | Version | Why |
| --- | --- | --- |
| m68k-elf binutils + gcc (C, with libgcc) | 2.47 / 16.2.0, built from source | ColdFire code that calls the OS (m68k-elf ABI). Same compiler Modded Cycles' committed C mods were built with, so their `--check` reproduces the bytes |
| binutils-m68k-linux-gnu, gcc-m68k-linux-gnu | Ubuntu 24.04 apt | elekloader's default prefix; Modded Cycles' `relocate_6ch.py --check` |
| Python 3.12 venv (`/opt/venv`) | unicorn 2.1.4, numpy 2.3.5, elekloader | emulator proofs, the elekloader linker and SDK |
| Node | 24.24.0 via nvm 0.42.0 | web flasher builds and checks |
| git, gh, ripgrep, make, build-essential | apt | |
| Reference checkouts in `/opt/refs` | pinned commits, listed in `/opt/refs/LOCK` | elekloader, drumkilla/elektron-model-tweaks, Modded-Cycles |

`ELEKLOADER_CROSS=m68k-elf-` is set. The repo is mounted at `/workspaces/model-samples-mods`; the
firmware folder on the host (`~/modded-samples-firmware`) is mounted **read-only** at `/firmware`.

`modded-samples-selftest` (inside the container) checks the toolchain: it compiles a ColdFire
hello world with elekloader's Model:Samples flags and runs it in unicorn as a ColdFire V4e, then
runs elekloader's firmware-free test suites, drumkilla's `tweak.py --list` and Modded Cycles'
firmware-free checks. With a `.syx` in the firmware folder it also checks the stock file's hash.

## Set up on Windows (WSL2)

One PowerShell command. It makes a WSL distro named `modded-samples` just for this, clones the
repo inside it and builds the container there (Docker Engine inside the distro, not Docker
Desktop). Allow 15 to 40 minutes the first time: gcc is compiled from source.

Download `tools/workstation/setup.ps1` from GitHub (open the file, then "Download raw file"; the
repo is private, so be signed in), then run it from the folder you saved it to:

```powershell
powershell -ExecutionPolicy Bypass -File .\setup.ps1
```

Halfway through it asks you to sign `gh` in to GitHub (a code to paste in the browser), so the
distro can clone the private repo. That login lives only in the distro.

If WSL isn't installed yet, it tells you to run `wsl --install --no-distribution` as Administrator
and restart first. It installs no Windows apps; it lists Elektron Transfer, FlexASIO and Ghidra
with their download pages for when you want them.

Then:

- Shell in the container: `wsl -d modded-samples -- ~/src/model-samples-mods/tools/workstation/shell`
- Stock firmware goes in `\\wsl$\modded-samples\home\dev\modded-samples-firmware` (outside the repo).
- Logs: `%USERPROFILE%\.modded-samples\SETUP-LOG-windows.md` and, inside the distro,
  `~/.modded-samples/SETUP-LOG.md`.

## Set up on Linux (or an existing WSL distro, or a Mac with Docker)

```sh
git clone https://github.com/kingof9x/Model-Samples-mods.git ~/src/model-samples-mods
~/src/model-samples-mods/tools/workstation/setup
```

The repo is private, so sign in first (`gh auth login`, or a git credential). It asks before installing anything outside the container (Docker via apt if it's missing; on a
Mac, install Docker Desktop or Podman first). Every step goes to `~/.modded-samples/SETUP-LOG.md`;
what it created is listed in `~/.modded-samples/installed.tsv`. Open a shell with
`tools/workstation/shell`, or run one command: `tools/workstation/shell make render`.

VS Code users can instead open the repo and pick "Reopen in Container"
([devcontainer.json](../.devcontainer/devcontainer.json)); make the firmware folder first.

## Uninstall

First push your work. Both scripts **refuse** while the repo has uncommitted or untracked files,
stashes, or commits that no branch on GitHub has.

| Machine | Command | Removes |
| --- | --- | --- |
| Windows | `powershell -ExecutionPolicy Bypass -File tools\workstation\uninstall.ps1` | the `modded-samples` WSL distro and everything in it, then the Windows-side log. Asks before each of Transfer, FlexASIO, Ghidra it finds (default no) |
| Linux / Mac | `tools/workstation/uninstall` | container, its home volume, image, repo clone, log. Asks (default no) before the firmware folder, Docker build cache, and any apt package or group setup added |

`tools/workstation/uninstall --dry-run` lists what would go and changes nothing.
`tools/workstation/uninstall --check` runs only the unpushed-work check.
Windows' `uninstall.ps1` works from a copy outside the repo, since the repo goes with the distro.

## Hardware safety (before any flash)

The container never touches the device. Before you flash anything yourself, have these ready (from
the plan): a USB-MIDI interface with 5-pin DIN and the TRS-to-DIN adapter (the startup-menu
recovery listens only on MIDI IN), a full Transfer backup, and the official
`model-samples_OS1.13.syx` in the firmware folder, never in the repo.
