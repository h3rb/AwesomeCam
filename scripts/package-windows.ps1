# SPDX-FileCopyrightText: 2026 Entergalactic LC
# SPDX-License-Identifier: GPL-3.0-or-later
<#
.SYNOPSIS
  Build a release and produce the NSIS installer, the portable ZIP and SHA256SUMS.
  Also copies the portable ZIP to build\portable-latest\ and unzips it into build\portable-test-latest\ for review.
.PARAMETER NoTestCopy
  Skip build\portable-latest\ and build\portable-test-latest\ (the release workflow passes it).
.EXAMPLE
  scripts\package-windows.ps1 -Channel github
.NOTES
  Needs QT_ROOT_DIR and NSIS 3 (makensis; CPack finds the default install folder). Downloads FFmpeg if missing.
  Output: build\windows-msvc-release\dist\, plus build\portable-latest\ (the ZIP) and build\portable-test-latest\
  (the ZIP unzipped, AwesomeCam.exe at its top). The test copy's data\ folder (portable settings) is kept across
  rebuilds. Close AwesomeCam if it runs from the test copy, or the script stops.
#>
param(
    [ValidateSet("dev", "github", "winget", "steam", "msstore", "epic", "gog", "itch")]
    [string]$Channel = "github",
    [string]$VersionSuffix = "",
    [switch]$NoTestCopy
)
$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
$preset = "windows-msvc-release"
$bin = Join-Path $root "build\$preset"
$dist = Join-Path $bin "dist"

# Packages must record to a file, which needs FFmpeg. fetch-ffmpeg.ps1 skips the download when the pinned build is present.
& (Join-Path $PSScriptRoot "fetch-ffmpeg.ps1")

& (Join-Path $PSScriptRoot "build.ps1") -Preset $preset `
    -ConfigureArgs @("-DAWESOMECAM_CHANNEL=$Channel", "-DAWESOMECAM_VERSION_SUFFIX=$VersionSuffix", "-DAWESOMECAM_WARNINGS_AS_ERRORS=ON",
                     "-DAWESOMECAM_WITH_FFMPEG=ON")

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

if (-not $NoTestCopy) {
    $zip = Get-ChildItem $dist -Filter "AwesomeCam-*-windows-x64-portable.zip" | Select-Object -First 1
    if (-not $zip) { throw "No portable ZIP in $dist" }

    $latest = Join-Path $root "build\portable-latest"
    New-Item -ItemType Directory -Force $latest | Out-Null
    Get-ChildItem $latest -Filter "AwesomeCam-*-portable.zip" | Remove-Item -Force
    Copy-Item $zip.FullName $latest

    # Unzipped copy for review. Its data\ folder holds the reviewer's portable settings, so it survives rebuilds.
    $test = Join-Path $root "build\portable-test-latest"
    New-Item -ItemType Directory -Force $test | Out-Null
    $testFull = (Resolve-Path $test).Path.TrimEnd('\') + '\'
    $running = Get-Process awesomecam -ErrorAction SilentlyContinue |
        Where-Object { $_.Path -and $_.Path.StartsWith($testFull, [StringComparison]::OrdinalIgnoreCase) }
    if ($running) {
        throw "AwesomeCam is running from $test. Close it, then run this script again (or pass -NoTestCopy)."
    }
    Get-ChildItem $test -Force | Where-Object Name -ne "data" | Remove-Item -Recurse -Force
    $tmp = Join-Path ([IO.Path]::GetTempPath()) ("awesomecam-portable-" + [Guid]::NewGuid().ToString("N"))
    try {
        Expand-Archive $zip.FullName $tmp
        $top = Get-ChildItem $tmp -Directory | Select-Object -First 1
        Get-ChildItem $top.FullName -Force | Where-Object Name -ne "data" | Move-Item -Destination $test
    } finally {
        Remove-Item -Recurse -Force $tmp -ErrorAction SilentlyContinue
    }
    Write-Host "Portable ZIP in $latest"
    Write-Host "Unzipped for review in $test (its data\ folder is kept)"
}