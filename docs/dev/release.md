# Release checklist

The steps for cutting a release, in order, with the command for each check. The policy behind them is in [standards.md § Releases](standards.md#releases); this page is what to tick off. Copy it into the release PR's description and tick as you go.

## 1. Before the release PR

- [ ] Every PR meant for the release is merged and `main` is green on Windows and Linux.
- [ ] Gap list for the release is reviewed (vault: the latest `2nd/log/` entry). Anything unfinished is cut or behind a flag.
- [ ] **Release 1 only: 120 fps capture works on real hardware** (the release-blocking feature). On a 120 Hz or faster display, record 60 s at 120 fps and check the report. First find that display's number (the line ends in "120 Hz" or more):

  ```powershell
  build\windows-msvc-release\src\cli\awesomecam-cli.exe capture --list
  ```

  Then record it with the test pattern, which changes the picture on every refresh. Without `--pattern` (which `--gate` turns on) an idle desktop sends few frames and the rate means nothing, and without `--display` the capture takes display 0, which may be a 60 Hz one:

  ```powershell
  build\windows-msvc-release\src\cli\awesomecam-cli.exe capture --display N --fps 120 --seconds 60 --gate --out $env:TEMP\fps120.mkv
  ```

  Pass: the `source` line says "expected 120 fps", the `rate` line shows at least 118 fps, the `gate` line says PASS (fewer than 0.5% of frames lost), and the file plays back smooth. Delete the test file afterwards. A virtual 120 Hz display is a stand-in, not proof ([capture.md](capture.md)).

## 2. Release PR

- [ ] Version bumped in the top-level `CMakeLists.txt` (`project(... VERSION X.Y.Z)`), and `AWESOMECAM_VERSION_SUFFIX` set for a pre-release (`-beta.1`, `-rc.1`) or left empty for stable.
- [ ] `CHANGELOG.md`: the Unreleased section becomes `X.Y.Z – date`.
- [ ] `THIRD_PARTY_NOTICES.md` matches the dependencies that ship (Qt, FFmpeg, whisper.cpp, QuickJS and anything added since the last release).
- [ ] Plugin API: if `kPluginApi` changed, [plugins.md](plugins.md) says what changed and old plugins still load or get a clear message.
- [ ] CI green on both platforms.

## 3. Smoke tests on Windows

Run these on the CI-built package, not a local build: download the portable ZIP from the CI run, unzip it to an empty folder and run `bin\awesomecam.exe` from there. To get that package before tagging, start a dry run of the release workflow, which builds the Windows package from a branch and drafts nothing:

```powershell
gh workflow run release.yml --ref main
gh run list --workflow release.yml --limit 1
gh run download <run id> -n windows -D $env:TEMP\awesomecam-dry-run
```

Each check below prints its steps and exits non-zero on failure.

| Check | Command | Pass |
|---|---|---|
| App starts | `AwesomeCam.exe` | Window opens, title ends in "(portable)" |
| Timeline editing | `bin\awesomecam.exe --strip-test strip.png a.mp4 b.mp4` | Every step prints ok; the PNG shows the strip |
| Project save and load | `bin\awesomecam.exe --edit-test edit.awesomecam a.mp4` | Split, move, save and reopen all print ok |
| Record marks | `bin\awesomecam.exe --marks-test` | The region picker and dimmer land on each display, the window outline round the window, and it ends "marks test passed" |
| Sidebar and modifiers | `bin\awesomecam.exe --sidebar-test shots a.mp4 b.mp4 model.obj` (an empty `shots` folder) | Every step prints ok and it ends "sidebar test passed"; the PNGs show the new-track line, the "no" ring and the template. Delete the folder. |
| Crash recovery | `--journal-crash j.awesomecam a.mp4 b.mp4`, then `--journal-recover j.awesomecam` | The recovered project matches |
| Crash reports (after PR 69 merges) | `bin\awesomecam.exe --crash-test` | A `.dmp` appears in `data\crashes\`; the next start shows the crash banner. Delete the dump. |
| Recording survives a kill | `scripts\crash-test.ps1` | The repaired file holds the recording up to the kill |
| Export | `bin\awesomecam.exe --export out.mp4 a.mp4` | `out.mp4` plays; length matches |
| Installer | Run the setup `.exe` on a clean VM, start the app from the Start menu, uninstall | Installs, runs and uninstalls cleanly |

Then the hands-on check on REMORSE: record the screen with mic and system audio, edit (split, trim, caption, callout), export, and watch the result. Capture cannot be tested in CI.

Delete every test recording and export when done.

## 4. Tag, sign and publish

- [ ] Tag the merged commit `vX.Y.Z` and push the tag. `release.yml` builds, tests, packages, writes `SHA256SUMS-*.txt` and drafts the GitHub Release.
- [ ] Signing (once the certificate exists): `awesomecam.exe`, `awesomecam-cli.exe`, the uninstaller and the setup `.exe` are signed before the checksums. Check one with `Get-AuthenticodeSignature`. Until then, releases are unsigned and SmartScreen warns; say so in the release notes.
- [ ] `SHA256SUMS-windows.txt` matches the downloaded files: `Get-FileHash -Algorithm SHA256 <file>`.
- [ ] Release notes: the CHANGELOG section, known issues, and the source offer for the LGPL/GPL parts.
- [ ] A person publishes the draft. Automation never does.

## 5. After publishing

- [ ] Update feed entry for the `github` channel.
- [ ] winget (stable only): `scripts\winget-manifest.ps1`, then validate, install-test and submit per `distribution/venues/winget/README.md`.
- [ ] Store builds per venue README, same version string.
- [ ] Vault: a History line for the release and a dev log entry.

A bad release is never deleted or re-tagged; follow it with a fixed one.
