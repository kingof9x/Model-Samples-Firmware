<#
.SYNOPSIS
  Removes everything setup.ps1 put on this Windows machine, in one command.

.DESCRIPTION
  1. Refuses if the repo inside the distro has work that isn't on GitHub (uncommitted or
     untracked files, stashes, commits no remote branch has). Push first, then run it again.
  2. Unregisters the "modded-samples" WSL distro, which deletes everything inside it at once:
     the repo clone, Docker Engine, the dev image and container, the firmware folder in it, logs.
     It asks first if your firmware folder in the distro still holds a .syx.
  3. For Elektron Transfer, FlexASIO and Ghidra: if one is installed, it asks before running its
     uninstaller (default no), since you may use it for other things.
  4. Deletes %USERPROFILE%\.modded-samples (the Windows-side log).

  WSL itself is left installed. To remove it too: Settings > Apps > Installed apps >
  "Windows Subsystem for Linux".

  This file runs fine from a copy outside the repo (the repo is deleted along with the distro).

.EXAMPLE
  powershell -ExecutionPolicy Bypass -File tools\workstation\uninstall.ps1
#>
param(
    [string]$Distro = 'modded-samples',
    [switch]$DryRun
)
$ErrorActionPreference = 'Stop'
$State = Join-Path $env:USERPROFILE '.modded-samples'
$Installed = Join-Path $State 'installed-windows.tsv'

function Confirm-Step($Question, [bool]$Default = $false) {
    $hint = if ($Default) { '[Y/n]' } else { '[y/N]' }
    $a = Read-Host "$Question $hint"
    if ([string]::IsNullOrWhiteSpace($a)) { return $Default }
    return $a -match '^[Yy]'
}

$madeBySetup = (Test-Path $Installed) -and (Select-String -SimpleMatch -Quiet -Path $Installed -Pattern "wsl-distro`t$Distro`t")
$existing = (wsl.exe --list --quiet) -replace "`0", '' | ForEach-Object { $_.Trim() } | Where-Object { $_ }
$hasDistro = $existing -contains $Distro
$report = @()

if ($hasDistro) {
    if (-not $madeBySetup) {
        Write-Host "WSL distro '$Distro' exists but setup.ps1 didn't record making it, so it is left alone."
        $hasDistro = $false
    }
}
if ($hasDistro) {
    Write-Host "`n==> Checking for work that isn't on GitHub (inside $Distro)"
    $check = 'if [ -x ~/src/model-samples-mods/tools/workstation/uninstall ]; then ~/src/model-samples-mods/tools/workstation/uninstall --check; else echo "no repo clone found in the distro"; fi'
    wsl.exe -d $Distro -- bash -lc $check
    if ($LASTEXITCODE -ne 0) {
        Write-Host "`nRefusing to uninstall. Push the work above, then run this again."
        exit 1
    }
    $fw = (wsl.exe -d $Distro -- bash -lc 'ls ~/modded-samples-firmware/*.syx 2>/dev/null') -replace "`0", ''
    Write-Host "`nThis deletes the WSL distro '$Distro' and everything in it: repo clone, Docker, dev image and container, logs."
    if ($fw) {
        Write-Host "Your firmware folder in the distro holds: $fw"
        Write-Host "Copy it out first if you want to keep it (\\wsl$\$Distro\home\...\modded-samples-firmware)."
    }
    if ($DryRun) { Write-Host 'Dry run: nothing removed.'; exit 0 }
    if (-not (Confirm-Step "Delete the '$Distro' distro now?")) { Write-Host 'Nothing removed.'; exit 1 }
    wsl.exe --terminate $Distro | Out-Null
    wsl.exe --unregister $Distro
    $report += "removed  WSL distro $Distro (and everything in it)"
} else {
    Write-Host "No '$Distro' distro to remove."
}

# Shared Windows apps: ask before each one that is installed.
$apps = @('Elektron Transfer', 'FlexASIO', 'Ghidra')
$keys = @('HKLM:\Software\Microsoft\Windows\CurrentVersion\Uninstall\*',
          'HKLM:\Software\WOW6432Node\Microsoft\Windows\CurrentVersion\Uninstall\*',
          'HKCU:\Software\Microsoft\Windows\CurrentVersion\Uninstall\*')
$entries = Get-ItemProperty $keys -ErrorAction SilentlyContinue | Where-Object { $_.DisplayName }
foreach ($app in $apps) {
    $e = $entries | Where-Object { $_.DisplayName -like "*$app*" } | Select-Object -First 1
    if (-not $e) {
        if ($app -eq 'Ghidra') { $report += 'note     Ghidra has no installer: delete its unzipped folder yourself if you added it' }
        continue
    }
    if ($DryRun) { Write-Host "Would ask about $($e.DisplayName)"; continue }
    if (Confirm-Step "$($e.DisplayName) is installed. You may use it for other things. Uninstall it?") {
        $cmd = if ($e.QuietUninstallString) { $e.QuietUninstallString } else { $e.UninstallString }
        Start-Process -Wait -FilePath 'cmd.exe' -ArgumentList '/c', $cmd
        $report += "removed  $($e.DisplayName)"
    } else {
        $report += "kept     $($e.DisplayName)"
    }
}

if (-not $DryRun -and (Test-Path $State)) {
    Remove-Item -Recurse -Force $State
    $report += "removed  $State (Windows-side log)"
}
Write-Host "`n==> Uninstall report"
$report | ForEach-Object { Write-Host "  $_" }
