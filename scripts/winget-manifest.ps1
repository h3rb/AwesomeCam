# SPDX-FileCopyrightText: 2026 Entergalactic LC
# SPDX-License-Identifier: GPL-3.0-or-later
<#
.SYNOPSIS
  Render winget manifests for a published GitHub Release.
.DESCRIPTION
  Downloads nothing: hashes the local installer, which must be byte-identical to the release asset.
  Output: build\winget\manifests\e\EntergalacticLC\CamAwesome\<version>\ (the winget-pkgs layout).
  Validate with -Validate (or `winget validate <dir>`), test with `winget install --manifest <dir>`,
  then submit with `wingetcreate submit <dir>` (needs a GitHub token; see distribution/venues/winget).
.EXAMPLE
  scripts\winget-manifest.ps1 -Version 0.1.0 -Installer build\windows-msvc-release\dist\CamAwesome-0.1.0-windows-x64-setup.exe
#>
param(
    [Parameter(Mandatory)] [string]$Version,
    [Parameter(Mandatory)] [string]$Installer,
    [string]$License = "GPL-3.0-or-later",
    [string]$ReleaseDate = (Get-Date -Format "yyyy-MM-dd"),
    # Also run `winget validate` on the result.
    [switch]$Validate
)
$ErrorActionPreference = "Stop"
if ($Version -match '-') { throw "winget gets stable releases only; $Version is a pre-release." }
$root = Split-Path -Parent $PSScriptRoot
$out = Join-Path $root "build\winget\manifests\e\EntergalacticLC\CamAwesome\$Version"
New-Item -ItemType Directory -Force $out | Out-Null
$sha = (Get-FileHash $Installer -Algorithm SHA256).Hash.ToUpper()

# UTF-8 without a byte-order mark: plain YAML for every tool (Windows PowerShell's -Encoding utf8 adds one).
$utf8 = New-Object System.Text.UTF8Encoding($false)
Get-ChildItem (Join-Path $root "packaging\winget\templates") -Filter *.yaml | ForEach-Object {
    $text = (Get-Content $_.FullName -Raw) `
        -replace '\{\{VERSION\}\}', $Version `
        -replace '\{\{INSTALLER_SHA256\}\}', $sha `
        -replace '\{\{RELEASE_DATE\}\}', $ReleaseDate `
        -replace '\{\{LICENSE\}\}', $License
    if ($text -match '\{\{[A-Z_0-9]+\}\}') { throw "$($_.Name): placeholder $($Matches[0]) has no value." }
    [System.IO.File]::WriteAllText((Join-Path $out $_.Name), $text, $utf8)
}
Write-Host "Manifests in $out"
if ($Validate) {
    winget validate --manifest $out
    if ($LASTEXITCODE -ne 0) { throw "winget validate failed ($LASTEXITCODE)." }
}
