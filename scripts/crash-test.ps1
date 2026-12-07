# SPDX-FileCopyrightText: 2026 Entergalactic LC
# SPDX-License-Identifier: GPL-3.0-or-later
# Crash test for recordings: starts awesomecam-cli capture, kills it without warning part-way through, and
# reports how much of the recording the file on disk still holds, per track, before and after
# `awesomecam-cli repair`. Needs ffprobe (third_party/ffmpeg/bin on Windows). Silent: no sound is played.
#
#   scripts/crash-test.ps1 [-Seconds 10] [-Format mkv] [-Mic] [-SystemAudio] [-Build build/windows-msvc-release]
param(
    [double]$Seconds = 10,
    [ValidateSet('mkv', 'mp4')][string]$Format = 'mkv',
    [switch]$Mic,
    [switch]$SystemAudio,
    [string]$Build = 'build/windows-msvc-release',
    [string]$OutDir = "$env:TEMP/awesomecam-crash-test"
)
$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
$cli = Join-Path $root "$Build/src/cli/awesomecam-cli.exe"
$ffbin = Join-Path $root 'third_party/ffmpeg/bin'
$env:PATH = "$ffbin;$env:PATH"
$ffprobe = Join-Path $ffbin 'ffprobe.exe'
New-Item -ItemType Directory -Force $OutDir | Out-Null
$out = Join-Path $OutDir "crash.$Format"
Remove-Item -ErrorAction SilentlyContinue $out, "$OutDir/crash.repaired.$Format"

# Record for much longer than we wait, so the kill always lands mid-recording.
$cliArgs = @('capture', '--synthetic', '--fps', '60', '--seconds', [string]($Seconds * 4), '--out', $out)
if ($Mic) { $cliArgs += @('--mic', 'default-mic') }
if ($SystemAudio) { $cliArgs += '--system-audio' }
$p = Start-Process -FilePath $cli -ArgumentList $cliArgs -PassThru -WindowStyle Hidden `
    -RedirectStandardOutput "$OutDir/cli.out.txt" -RedirectStandardError "$OutDir/cli.err.txt"
# Wait until the file exists, then let it record for $Seconds.
$deadline = (Get-Date).AddSeconds(20)
while (-not (Test-Path $out) -and (Get-Date) -lt $deadline -and -not $p.HasExited) { Start-Sleep -Milliseconds 50 }
if (-not (Test-Path $out)) { throw "no recording appeared: $(Get-Content -Raw "$OutDir/cli.err.txt")" }
$started = Get-Date
Start-Sleep -Milliseconds ([int]($Seconds * 1000))
$elapsed = ((Get-Date) - $started).TotalSeconds
Stop-Process -Id $p.Id -Force   # TerminateProcess: no destructors, no trailer
$ErrorActionPreference = "Continue"  # ffprobe reports the truncation on stderr
$p.WaitForExit()

function Measure-Tracks([string]$file) {
    # Last packet end time per stream, read packet by packet (does not trust the header's duration).
    $json = & $ffprobe -v quiet -show_entries 'stream=index,codec_type:stream_tags=title:format=duration' -of json $file 2>$null | ConvertFrom-Json
    if ($null -eq $json) { return $null }
    $rows = foreach ($s in $json.streams) {
        $last = & $ffprobe -v quiet -select_streams $s.index -show_entries 'packet=pts_time,duration_time' -of csv=p=0 $file 2>$null |
            ForEach-Object { $f = $_.Split(','); [double]$f[0] + ($(if ($f.Count -gt 1 -and $f[1]) { [double]$f[1] } else { 0 })) } |
            Measure-Object -Maximum
        [pscustomobject]@{ track = "$($s.index) $($s.codec_type) $($s.tags.title)"; seconds = [math]::Round($last.Maximum, 2) }
    }
    [pscustomobject]@{ header = $json.format.duration; tracks = $rows }
}

Write-Output ("killed after {0:N2} s of recording; file {1:N1} MB" -f $elapsed, ((Get-Item $out).Length / 1MB))
$before = Measure-Tracks $out
if ($null -eq $before) {
    Write-Output 'as left: ffprobe cannot open the file'
} else {
    Write-Output "as left: header duration $($before.header)"
    $before.tracks | ForEach-Object { Write-Output ("  {0,-40} {1,8:N2} s (lost {2:N2} s)" -f $_.track, $_.seconds, ($elapsed - $_.seconds)) }
}
$repaired = Join-Path $OutDir "crash.repaired.$Format"
& $cli repair $out $repaired
if ($LASTEXITCODE -eq 0 -and (Test-Path $repaired)) {
    $after = Measure-Tracks $repaired
    Write-Output "repaired: header duration $($after.header)"
    $after.tracks | ForEach-Object { Write-Output ("  {0,-40} {1,8:N2} s" -f $_.track, $_.seconds) }
}
