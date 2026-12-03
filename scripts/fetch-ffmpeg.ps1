# SPDX-FileCopyrightText: 2026 Entergalactic LC
# SPDX-License-Identifier: GPL-3.0-or-later
<#
.SYNOPSIS
  Download the pinned LGPL shared FFmpeg build for Windows into third_party/ffmpeg.
.DESCRIPTION
  Source: BtbN/FFmpeg-Builds (GitHub). The release branch build is pinned by tag, file name and SHA-256,
  so every machine and CI run links the same FFmpeg. To bump: pick a newer autobuild tag, copy the
  n<version> win64-lgpl-shared line from its checksums.sha256, update the three values below and
  THIRD_PARTY_NOTICES.md in the same change.
.EXAMPLE
  scripts\fetch-ffmpeg.ps1
#>
param([string]$Destination = (Join-Path (Split-Path -Parent $PSScriptRoot) "third_party\ffmpeg"))
$ErrorActionPreference = "Stop"

$Tag    = "autobuild-2026-12-02-15-56"
$Asset  = "ffmpeg-n9.1-7-gb19b76de55-win64-lgpl-shared-9.1.zip"
$Sha256 = "22d3dc1b72e6c9c4f84034450dd98fb9c138583739d4dc5dd4c8aff19054bd52"

$stamp = Join-Path $Destination "PINNED.txt"
if ((Test-Path $stamp) -and ((Get-Content $stamp -Raw).Trim() -eq $Asset)) {
    Write-Host "FFmpeg $Asset already in $Destination"
    return
}

$work = Join-Path ([IO.Path]::GetTempPath()) ("ffmpeg-" + [guid]::NewGuid())
New-Item -ItemType Directory $work | Out-Null
try {
    $zip = Join-Path $work $Asset
    Invoke-WebRequest -UseBasicParsing -Uri "https://github.com/BtbN/FFmpeg-Builds/releases/download/$Tag/$Asset" -OutFile $zip
    $actual = (Get-FileHash $zip -Algorithm SHA256).Hash.ToLowerInvariant()
    if ($actual -ne $Sha256) { throw "SHA-256 mismatch for $Asset`: expected $Sha256, got $actual" }
    Expand-Archive $zip -DestinationPath $work
    $unpacked = Get-ChildItem $work -Directory | Select-Object -First 1
    if (Test-Path $Destination) { Remove-Item -Recurse -Force $Destination }
    New-Item -ItemType Directory -Force (Split-Path -Parent $Destination) | Out-Null
    Move-Item $unpacked.FullName $Destination
    Set-Content -Path $stamp -Value $Asset -Encoding ascii
    Write-Host "FFmpeg $Asset -> $Destination"
} finally {
    Remove-Item -Recurse -Force $work -ErrorAction SilentlyContinue
}
