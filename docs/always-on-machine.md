# Running the dev environment on an always-on machine with Remote Control

An always-on machine (a spare PC, a mini PC, a home server) can hold the dev container so Claude
can build, run the emulator and run tests while your laptop is closed. Claude drives it through
Remote Control and reports back in the project. Flashing the Model:Samples always stays with you.

## 1. Set up the machine

Pick the line that matches the machine:

- **Windows:** run `tools\workstation\setup.ps1` ([dev-environment.md](dev-environment.md#set-up-on-windows-wsl2)).
- **Linux:** run `tools/workstation/setup` ([dev-environment.md](dev-environment.md#set-up-on-linux-or-an-existing-wsl-distro-or-a-mac-with-docker)).

Check it worked: `tools/workstation/shell modded-samples-selftest` ends with a list of `PASS`
lines and no `FAIL`.

Then sign `gh` in once inside the container, so Claude can push branches and open PRs from there:

```sh
tools/workstation/shell gh auth login
```

(The login lives in the container's home volume, which uninstall removes.)

## 2. Turn on Remote Control

**With the Claude desktop app** (Windows, macOS): open Settings > Claude Code > Remote Control,
make sure the switch is on, choose **Add folder**, and add the repo clone:

- Linux / Mac: `~/src/model-samples-mods`
- Windows (WSL): `\\wsl$\modded-samples\home\dev\src\model-samples-mods`. If the app won't take a
  WSL path, use the terminal way below inside the distro instead.

**Without the desktop app** (a headless Linux box, or inside the WSL distro): install Claude Code in
that machine or distro, then run Remote Control from the repo folder in a terminal that stays open
(tmux or screen keeps it running after you log out):

```sh
cd ~/src/model-samples-mods
claude remote-control
```

Inside the `modded-samples` WSL distro, Claude Code is removed with the distro by `uninstall.ps1`.

## 3. Keep it reachable

- The machine stays on and signed in; turn off sleep (Windows: Settings > System > Power).
- On Windows, WSL shuts a distro down when nothing uses it. The open `claude remote-control`
  terminal, or a running container, keeps it up.

## 4. What Claude does there, and what it doesn't

A thread in this project starts a Remote Control session on that folder. It runs commands through
`tools/workstation/shell` (builds, unicorn proofs, elekloader lint and patch into a `.syx` file),
pushes a branch and opens a PR. It can read the stock file in `/firmware` read-only, to check
hashes and build test images.

It never flashes the device, never commits or uploads the stock firmware, and never runs the web
flasher. You flash the built file yourself, after reading the PR's build notes.

## 5. Remove it

Push everything, then run the uninstall for that machine
([dev-environment.md](dev-environment.md#uninstall)). Turn Remote Control off or remove the folder
in the desktop app's settings.
