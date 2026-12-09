# SPDX-FileCopyrightText: 2026 Entergalactic LC
# SPDX-License-Identifier: GPL-3.0-or-later
<#
.SYNOPSIS
  Build a Linux preset inside WSL2 from Windows.
.DESCRIPTION
  Copies the source tree into the distro's own filesystem (~/src/CanAwesome) with rsync and builds there.
  Building straight from /mnt/e is several times slower and mixes Windows and Linux build trees.
  Results land in ~/src/CanAwesome/build/<preset> inside the distro.
.EXAMPLE
  scripts\build-wsl.ps1 -Preset linux-gcc-debug
  scripts\build-wsl.ps1 -Preset core-only -Distro Ubuntu-24.04
.NOTES
  First run scripts/setup-linux.sh inside the distro.
#>
param(
    [string]$Preset = "linux-gcc-debug",
    [string]$Distro = "Ubuntu",
    [switch]$NoTest
)
$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
$wslRoot = (wsl.exe -d $Distro -- wslpath -a ($root -replace '\\', '/')).Trim()
$test = if ($NoTest) { "true" } else { "ctest --preset $Preset" }

$script = @"
set -euo pipefail
exec 2>&1   # Windows PowerShell 5.1 treats any stderr line from wsl.exe as a fatal error
mkdir -p ~/src/CanAwesome
rsync -a --delete --exclude build/ --exclude .git/ --exclude distribution/secrets/ '$wslRoot/' ~/src/CanAwesome/
cd ~/src/CanAwesome
[ -f ~/.canawesome-env ] && . ~/.canawesome-env
cmake --preset $Preset
cmake --build --preset $Preset
$test
"@
wsl.exe -d $Distro -- bash -lc $script
if ($LASTEXITCODE) { throw "WSL build failed ($LASTEXITCODE)" }
