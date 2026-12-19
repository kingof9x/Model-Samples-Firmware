# Windows: puts the whole modded-samples toolchain in its own WSL distro named "modded-samples",
# so uninstalling is one command (windows-uninstall.ps1). Needs WSL 2.4 or newer (wsl --update).
#   powershell -ExecutionPolicy Bypass -File tools\workstation\windows-setup.ps1
$ErrorActionPreference = "Stop"
$Distro = "modded-samples"
$Fw = Join-Path $env:USERPROFILE "modded-samples-firmware"
$State = Join-Path $env:USERPROFILE ".modded-samples"
New-Item -ItemType Directory -Force -Path $State | Out-Null
$Log = Join-Path $State "SETUP-LOG.md"
function Log($m) { $line = "- $(Get-Date -Format o)  $m"; Write-Host $line; Add-Content $Log $line }

if ((wsl --list --quiet) -contains $Distro) { Log "WSL distro $Distro already exists, reusing it" }
else {
  Log "creating WSL distro $Distro (Ubuntu 24.04)"
  wsl --install Ubuntu-24.04 --name $Distro --no-launch
}
if (-not (Test-Path $Fw)) { New-Item -ItemType Directory -Path $Fw | Out-Null; Log "created firmware folder $Fw" }

$Script = (Resolve-Path "$PSScriptRoot\install-toolchain.sh").Path
$WslScript = (wsl -d $Distro -u root wslpath -a "$Script").Trim()
Log "installing the toolchain inside $Distro"
wsl -d $Distro -u root bash "$WslScript"

Log "cloning kingof9x/Model-Samples-mods into ~/src inside $Distro"
wsl -d $Distro -u root bash -lc "mkdir -p /root/src && cd /root/src && (test -d Model-Samples-mods || git clone https://github.com/kingof9x/Model-Samples-mods)"

Write-Host ""
Write-Host "Done. Put model-samples_OS1.13.syx in $Fw"
Write-Host "Open the dev shell with:  wsl -d $Distro"
