<#
.SYNOPSIS
  Sets up the modded-samples dev environment on Windows in its own WSL2 distro.

.DESCRIPTION
  Everything goes into one WSL distro named "modded-samples" (Ubuntu 24.04), so uninstall.ps1
  can remove all of it with one `wsl --unregister`. Inside that distro it clones the repo to
  ~/src/model-samples-mods and runs tools/workstation/setup, which installs Docker Engine inside
  the distro (not Docker Desktop) and builds the dev container.

  Every step is written to %USERPROFILE%\.modded-samples\SETUP-LOG-windows.md. The Linux side
  keeps its own log inside the distro (~/.modded-samples/SETUP-LOG.md).

  It installs no Windows apps. Elektron Transfer, FlexASIO and Ghidra are listed with their
  download pages for you to install yourself, if and when you want them.

  It never flashes a device and never downloads Elektron firmware.

.EXAMPLE
  powershell -ExecutionPolicy Bypass -File tools\workstation\setup.ps1
#>
param(
    [string]$Distro = 'modded-samples',
    [string]$LinuxUser = 'dev',
    [string]$RepoUrl = 'https://github.com/kingof9x/Model-Samples-mods.git',
    [string]$Branch = 'main',
    [switch]$Yes
)
$ErrorActionPreference = 'Stop'

$State = Join-Path $env:USERPROFILE '.modded-samples'
$Log = Join-Path $State 'SETUP-LOG-windows.md'
$Installed = Join-Path $State 'installed-windows.tsv'
New-Item -ItemType Directory -Force -Path $State | Out-Null
if (-not (Test-Path $Log)) {
    @('# modded-samples Windows setup log', '',
      "Machine: $env:COMPUTERNAME. uninstall.ps1 removes what installed-windows.tsv lists.", '',
      '| When (UTC) | Action | What | Detail |', '| --- | --- | --- | --- |') | Set-Content -Encoding UTF8 $Log
}
function Write-Log($Action, $What, $Detail = '') {
    $row = "| $((Get-Date).ToUniversalTime().ToString('yyyy-MM-ddTHH:mm:ssZ')) | $Action | $What | $Detail |"
    Add-Content -Encoding UTF8 $Log $row
    Write-Host "  [log] ${Action}: $What $Detail"
}
function Add-Record($Kind, $Name, $Detail) {
    $line = "$Kind`t$Name`t$Detail"
    if (-not ((Test-Path $Installed) -and (Select-String -SimpleMatch -Quiet -Path $Installed -Pattern $line))) {
        Add-Content -Encoding UTF8 $Installed $line
    }
}
function Confirm-Step($Question, [bool]$Default = $true) {
    if ($Yes) { return $Default }
    $hint = if ($Default) { '[Y/n]' } else { '[y/N]' }
    $a = Read-Host "$Question $hint"
    if ([string]::IsNullOrWhiteSpace($a)) { return $Default }
    return $a -match '^[Yy]'
}

Write-Log 'setup started' 'setup.ps1' "distro $Distro"

# 1. WSL itself
Write-Host "`n==> 1/4 WSL"
$wslOk = $true
try { wsl.exe --status | Out-Null; if ($LASTEXITCODE -ne 0) { $wslOk = $false } } catch { $wslOk = $false }
if (-not $wslOk) {
    Write-Host 'WSL is not installed. Run this in an Administrator PowerShell, restart Windows, then run setup.ps1 again:'
    Write-Host '  wsl --install --no-distribution'
    Write-Log 'stopped' 'WSL missing' 'asked you to run: wsl --install --no-distribution'
    exit 1
}
wsl.exe --update | Out-Null
Write-Log 'found' 'WSL' ((wsl.exe --version | Select-Object -First 1) -replace "`0", '')

# 2. The project's own distro
Write-Host "`n==> 2/4 WSL distro '$Distro'"
$existing = (wsl.exe --list --quiet) -replace "`0", '' | ForEach-Object { $_.Trim() } | Where-Object { $_ }
if ($existing -contains $Distro) {
    Write-Log 'using distro' $Distro 'already existed'
} else {
    if (-not (Confirm-Step "Create a WSL distro '$Distro' (Ubuntu 24.04, about 1 GB before the build) for this project?")) { exit 1 }
    wsl.exe --install Ubuntu-24.04 --name $Distro --no-launch
    if ($LASTEXITCODE -ne 0) { throw "wsl --install failed ($LASTEXITCODE). WSL 2.4.4 or newer is needed for --name: run wsl --update." }
    Add-Record 'wsl-distro' $Distro 'made by setup.ps1; uninstall.ps1 unregisters it'
    Write-Log 'created distro' $Distro 'Ubuntu-24.04'
    $boot = @"
set -e
id $LinuxUser >/dev/null 2>&1 || useradd -m -s /bin/bash -G sudo $LinuxUser
echo '$LinuxUser ALL=(ALL) NOPASSWD:ALL' > /etc/sudoers.d/$LinuxUser
chmod 0440 /etc/sudoers.d/$LinuxUser
printf '[user]\ndefault=$LinuxUser\n[boot]\nsystemd=true\n' > /etc/wsl.conf
"@
    wsl.exe -d $Distro -u root -- bash -c ($boot -replace "`r", '')
    wsl.exe --terminate $Distro | Out-Null
    Write-Log 'configured distro' $Distro "default user $LinuxUser, systemd on"
}

# 3. Repo + dev container, inside the distro
Write-Host "`n==> 3/4 Repo and dev container (inside $Distro; the first build takes 15-40 minutes)"
$inner = @"
set -e
command -v git >/dev/null && command -v gh >/dev/null || { sudo apt-get update -qq && sudo apt-get install -y -qq git gh; }
# The repo is private: sign gh in (opens a browser code flow), and let git use that login.
gh auth status >/dev/null 2>&1 || gh auth login --hostname github.com --git-protocol https --web
gh auth setup-git
mkdir -p ~/src
[ -d ~/src/model-samples-mods/.git ] || git clone --branch '$Branch' '$RepoUrl' ~/src/model-samples-mods
cd ~/src/model-samples-mods
tools/workstation/setup --yes
"@
wsl.exe -d $Distro -- bash -lc ($inner -replace "`r", '')
if ($LASTEXITCODE -ne 0) { Write-Log 'linux setup' 'FAILED' "exit $LASTEXITCODE; log inside the distro at ~/.modded-samples/SETUP-LOG.md"; exit 1 }
Write-Log 'linux setup' 'done' 'repo at ~/src/model-samples-mods; log at ~/.modded-samples/SETUP-LOG.md in the distro'

# 4. Windows apps: listed, never installed by this script
Write-Host "`n==> 4/4 Windows apps (install yourself when you need them)"
Write-Host '  Elektron Transfer 1.9.5+ : https://www.elektron.se/support-downloads/transfer'
Write-Host '  FlexASIO (USB audio test): https://github.com/dechamps/FlexASIO/releases'
Write-Host '  Ghidra (optional)        : https://github.com/NationalSecurityAgency/ghidra/releases'
Write-Host '  Chrome or Edge for the web flashers (Web MIDI)'
Write-Log 'listed apps' 'Transfer, FlexASIO, Ghidra' 'not installed by setup; uninstall.ps1 asks about each one it finds'

Write-Log 'setup finished' '' ''
Write-Host "`nDone. Open the dev shell:  wsl -d $Distro -- ~/src/model-samples-mods/tools/workstation/shell"
Write-Host "Firmware folder (put model-samples_OS1.13.syx here): \\wsl$\$Distro\home\$LinuxUser\modded-samples-firmware"
Write-Host "Remove everything later:   powershell -ExecutionPolicy Bypass -File tools\workstation\uninstall.ps1"
