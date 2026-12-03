# SPDX-FileCopyrightText: 2026 Entergalactic LC
# SPDX-License-Identifier: GPL-3.0-or-later
<#
.SYNOPSIS
  Build a release and produce the NSIS installer, the portable ZIP and SHA256SUMS.
.EXAMPLE
  scripts\package-windows.ps1 -Channel github
.NOTES
  Needs QT_ROOT_DIR and NSIS 3 (makensis; CPack finds the default install folder). Downloads FFmpeg if missing.
  Output: build\windows-msvc-release\dist\
#>
param(
    [ValidateSet("dev", "github", "winget", "steam", "msstore", "epic", "gog", "itch")]
    [string]$Channel = "github",
    [string]$VersionSuffix = ""
)
$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
$preset = "windows-msvc-release"
$bin = Join-Path $root "build\$preset"
$dist = Join-Path $bin "dist"

# Packages must record to a file, which needs FFmpeg. fetch-ffmpeg.ps1 skips the download when the pinned build is present.
& (Join-Path $PSScriptRoot "fetch-ffmpeg.ps1")

& (Join-Path $PSScriptRoot "build.ps1") -Preset $preset `
    -ConfigureArgs @("-DCAMAWESOME_CHANNEL=$Channel", "-DCAMAWESOME_VERSION_SUFFIX=$VersionSuffix", "-DCAMAWESOME_WARNINGS_AS_ERRORS=ON",
                     "-DCAMAWESOME_WITH_FFMPEG=ON")

$generators = "ZIP"
if ((Get-Command makensis.exe -ErrorAction SilentlyContinue) -or (Test-Path "${env:ProgramFiles(x86)}\NSIS\makensis.exe")) {
    $generators = "NSIS;ZIP"
} else {
    Write-Warning "NSIS not found; installer skipped. winget needs the installer."
}

# TODO(signing): sign bin\*.exe in the install tree before CPack builds the installer (needs a custom
# NSIS template or CPACK_PRE_BUILD_SCRIPTS), then sign the setup .exe. See docs/dev/standards.md#signing.

if (Test-Path $dist) { Remove-Item -Recurse -Force $dist }
Push-Location $bin
try {
    cpack -G $generators -B $dist;   if ($LASTEXITCODE) { throw "cpack failed" }
} finally {
    Pop-Location
}
Remove-Item -Recurse -Force (Join-Path $dist "_CPack_Packages") -ErrorAction SilentlyContinue

Get-ChildItem $dist -File | Where-Object Extension -in ".zip", ".exe" | ForEach-Object {
    "{0}  {1}" -f (Get-FileHash $_.FullName -Algorithm SHA256).Hash.ToLower(), $_.Name
} | Set-Content -Encoding ascii (Join-Path $dist "SHA256SUMS-windows.txt")
Write-Host "Packages in $dist"
