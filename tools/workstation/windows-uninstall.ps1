# Removes everything windows-setup.ps1 added: the "modded-samples" WSL distro (toolchain and
# repo clone inside it), and, if you say yes, the firmware folder. Push your work first.
#   powershell -ExecutionPolicy Bypass -File tools\workstation\windows-uninstall.ps1
$ErrorActionPreference = "Stop"
$Distro = "modded-samples"
$Fw = Join-Path $env:USERPROFILE "modded-samples-firmware"
$State = Join-Path $env:USERPROFILE ".modded-samples"

if ((wsl --list --quiet) -contains $Distro) {
  $dirty = wsl -d $Distro -u root bash -lc "cd /root/src/Model-Samples-mods 2>/dev/null && { git status --porcelain; git log --branches --not --remotes --oneline; }"
  if ($dirty) { Write-Host "The repo inside $Distro has work that is not on GitHub. Push it first."; exit 1 }
  Write-Host "Removing WSL distro $Distro"
  wsl --unregister $Distro
}
if ((Test-Path $Fw) -and ((Read-Host "Delete $Fw (your copy of the stock OS)? [y/N]") -eq "y")) { Remove-Item -Recurse -Force $Fw }
if (Test-Path $State) { Remove-Item -Recurse -Force $State }
Write-Host "Done. Apps you installed yourself (Elektron Transfer, FlexASIO, Ghidra) are listed in docs/dev-setup.md with how to remove them."
