# SPDX-FileCopyrightText: 2026 Entergalactic LC
# SPDX-License-Identifier: GPL-3.0-or-later
<#
.SYNOPSIS
  Configure, build and test a CMake preset on Windows with MSVC.
.EXAMPLE
  scripts\build.ps1 -Preset windows-msvc-debug
  scripts\build.ps1 -Preset core-only          # no Qt needed
.NOTES
  Set QT_ROOT_DIR to the Qt kit, e.g. C:\Qt\6.12.1\msvc2022_64. aqtinstall and the CI action set it for you.
#>
param(
    [string]$Preset = "windows-msvc-debug",
    [string[]]$ConfigureArgs = @(),
    [switch]$NoTest,
    [switch]$Install
)
$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot

# Enter the newest Visual Studio developer environment (x64) unless already inside one.
if (-not $env:VSCMD_VER) {
    $vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
    $vs = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
    if (-not $vs) { throw "No Visual Studio with the C++ x64 tools found." }
    $env:Path = "$(Split-Path $vswhere);$env:Path"   # VsDevCmd calls vswhere by name
    Import-Module (Join-Path $vs "Common7\Tools\Microsoft.VisualStudio.DevShell.dll")
    Enter-VsDevShell -VsInstallPath $vs -SkipAutomaticLocation -DevCmdArguments "-arch=x64 -host_arch=x64" | Out-Null
}

Push-Location $root
try {
    cmake --preset $Preset @ConfigureArgs; if ($LASTEXITCODE) { throw "configure failed" }
    cmake --build --preset $Preset;       if ($LASTEXITCODE) { throw "build failed" }
    if (-not $NoTest) {
        ctest --preset $Preset;           if ($LASTEXITCODE) { throw "tests failed" }
    }
    if ($Install) {
        cmake --install "build/$Preset";  if ($LASTEXITCODE) { throw "install failed" }
    }
} finally {
    Pop-Location
}
