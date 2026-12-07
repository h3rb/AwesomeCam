# Development standards

How AwesomeCam is documented, versioned, signed, released and updated. Applies to every contributor, human or agent. Where this conflicts with the dev plan, this file wins; the conflicts are listed at the end.

## Ownership and licensing

- Copyright holder: **Entergalactic LC, a Wyoming limited liability company**. Team name: **AwesomeCam Team**. The team name is a credit, not a legal entity; it never appears alone in a copyright line.
- License: **GPL-3.0-or-later** (`LICENSE`). Store editions are sold under the same license; buyers pay for convenience and support, and may receive the source.
- Every source file starts with:

  ```cpp
  // SPDX-FileCopyrightText: 2026 Entergalactic LC
  // SPDX-License-Identifier: GPL-3.0-or-later
  ```

- Year in notices: the year of first publication. Do not bump it yearly.
- Outside contributions require the [CLA](../../CLA.md), signed through CLA Assistant (setup: [cla-setup.md](cla-setup.md)). Contributors keep copyright and license their work to Entergalactic LC with the right to relicense. A disclaimer or DCO sign-off is not enough: it records no assent to relicensing and grants no patent license.
- **The CLA text is a draft. Have a lawyer review it before paid editions launch.**
- Third-party code must be under a GPL-3.0-compatible license.
- Third-party components: `THIRD_PARTY_NOTICES.md` lists everything shipped. Changing a shipped dependency updates it in the same change. Qt and FFmpeg stay dynamically linked (LGPL).

## Documentation

Where things go:

| Content | Place |
|---|---|
| How to use the product | `docs/user/` |
| How to build, the architecture, how to contribute | `docs/dev/` |
| Why something is the way it is | `2nd/decisions/NNNN Title.md`, listed in `2nd/Decisions.md` |
| What happened on a day | `2nd/log/YYYY-MM-DD.md` |
| Milestones | `2nd/History.md` |
| What changed for users | `CHANGELOG.md` |
| Venue setup | `distribution/venues/<venue>/README.md` |
| What a piece of code does and why | Comments in the code |

Rules:

1. A change that alters behaviour updates the docs in the same pull request. A PR without the doc change is not done.
2. Write direct and concise. Lead with the answer. No filler, no marketing voice, no "simply" or "just".
3. Markdown only. File names lowercase with hyphens (`docs/dev/building.md`). Vault notes keep their title-case names.
4. One topic per file. Link instead of repeating; a fact lives in one place.
5. Commands are copy-pasteable and tested. Show PowerShell for Windows, bash for Linux.
6. Mark unverified claims ("guess", "from memory, verify") as the dev plan does. Remove the mark once checked.
7. Code comments explain why, not what. Public headers of the plugin and command APIs get doc comments; no generated API site until the plugin API freezes at 1.0.
8. Decisions that are costly to reverse (stack, file format, plugin API, license, venue) get a numbered decision note before or with the change. Numbers are never reused. Superseded notes stay, marked.
9. User docs are written when a feature ships, not before. Placeholder pages are not allowed.

## Versioning

- [SemVer 2.0](https://semver.org/). The version lives in one place: `project(VERSION …)` in the root `CMakeLists.txt`. Everything else (binary metadata, installer, manifests, release tag) derives from it.
- Before 1.0: the monthly release bumps MINOR (`0.3.0`); fixes between bump PATCH (`0.3.1`). MINOR may break project files only with a migration.
- From 1.0: MAJOR for breaking project-file or plugin-API changes.
- Pre-releases: `-beta.N` (feature complete, testing) and `-rc.N` (release candidate). Set with `AWESOMECAM_VERSION_SUFFIX`.
- Tags: annotated, `vX.Y.Z[-pre]`, on a `main` commit. The release workflow refuses a tag that does not match `CMakeLists.txt` or has no `CHANGELOG.md` section.
- Bump the version in `CMakeLists.txt` in the release PR, not on tag push.
- Venue mappings: Windows file version `X.Y.Z.0`; MSIX `X.Y.Z.0` (Store requires the fourth part to be 0); Steam and itch take the full string as a label.

## Changelog

- `CHANGELOG.md`, [Keep a Changelog](https://keepachangelog.com/en/1.1.0/) format, sections Added, Changed, Deprecated, Removed, Fixed, Security.
- Every PR with a user-visible effect adds one line under `## [Unreleased]`, written for users ("Recording no longer stops when the editor crashes"), not for developers.
- The release PR renames `Unreleased` to `## [X.Y.Z] - YYYY-MM-DD` and opens a new empty `Unreleased`.
- GitHub Release notes are extracted from that section by the workflow. Store "what's new" text is a shortened copy.

## Release channels

| Channel | What | Where | Who gets it |
|---|---|---|---|
| Nightly | Every green `main` build | CI workflow artifacts (not the Releases page) | Testers who fetch them |
| Beta | `-beta.N`, `-rc.N` | GitHub pre-release, Steam beta branch, itch `*-beta` channel | Opt-in users |
| Stable | `X.Y.Z` | GitHub Release, winget, stores | Everyone |

The in-app updater follows Stable by default; users can opt into Beta. winget gets Stable only.

## Releases

Cadence: monthly, first Monday, per the dev plan. Ship what is merged; cut unfinished features behind flags. Patch releases as needed.

Process (the step-by-step checklist with commands: [release.md](release.md)):

1. **Release PR**: bump the version in `CMakeLists.txt`, finalize `CHANGELOG.md`, bump `THIRD_PARTY_NOTICES.md` if dependencies moved. CI green on both platforms.
2. **Hardware check** on REMORSE: install the CI-built package (not a local build), record, edit, export. Capture is not testable in CI or WSL2.
3. **Tag** `vX.Y.Z` on the merged commit and push the tag. `release.yml` builds, tests, packages, writes `SHA256SUMS-*.txt` and drafts the GitHub Release.
4. **Sign** (once a certificate exists): the workflow signs `awesomecam.exe`, `awesomecam-cli.exe`, the NSIS uninstaller and the setup `.exe` before checksums are computed. Signing the uninstaller embedded in an NSIS installer needs a custom CPack NSIS template; set that up with the certificate.
5. **Publish** the draft. A person does this; automation never publishes.
6. **Update feed**: publish the signed appcast entry for the release (see Auto-updates).
7. **winget**: render, validate, install-test and submit manifests (`distribution/venues/winget/README.md`). Stable only.
8. **Stores**: build each store edition with its `AWESOMECAM_CHANNEL` from the same tag and upload per venue README. Same version string everywhere.
9. **Vault**: History line for the release, dev log entry.

Hotfixes: fix on `main` and release `X.Y.Z+1` from `main`. Branch `release/X.Y` from the tag only if `main` holds unreleasable work; merge the fix to `main` first, then cherry-pick.

A release is never deleted or re-tagged. A bad release is followed by a fixed one; yank it from winget and the update feed.

## Signing

Windows binaries and installers are Authenticode-signed with an RFC 3161 timestamp. Unsigned builds trigger SmartScreen warnings and are allowed only for nightlies.

| Option | Publisher shown | Cost | Fit |
|---|---|---|---|
| Azure Artifact Signing (formerly Trusted Signing) | Entergalactic LC | About $10/month (verify) | **Recommended.** Certificate in the company name; CI-friendly. Requires organization identity validation; check whether a newly formed LLC qualifies |
| SignPath Foundation | SignPath Foundation, not Entergalactic LC | Free | Open-source projects only (GPL qualifies). Brands every binary with someone else's name, and may not cover the paid store builds; poor fit for a company-owned product |
| EV certificate from a CA | Entergalactic LC | Hundreds per year plus hardware token | No longer gives instant SmartScreen reputation; no advantage over Azure |

Store builds: Microsoft Store signs MSIX itself; Steam, Epic and itch do not require signing, but sign the executables anyway so SmartScreen and antivirus treat them the same.

Linux: `SHA256SUMS-linux.txt` is signed with the release key (minisign, Ed25519). The public key is published in the README and on the website.

Keys: never in the repo. Locally in `distribution/secrets/`, in CI as repository secrets. The update-feed signing key is separate from the checksum key, and both have an offline backup held by Entergalactic LC.

## Auto-updates

The distribution channel is fixed at build time (`AWESOMECAM_CHANNEL`). Only `github` and `winget` builds contain an updater; store builds have it compiled out, because Steam, Microsoft Store, Epic and itch policies require their own client to update the app.

| Build | Update path |
|---|---|
| Windows `github`, `winget` | In-app updater: WinSparkle |
| Windows portable ZIP | Notify only; link to the release page |
| Linux `.deb`, `.tar.gz` | Notify only; link to the release page |
| Flatpak | None (Flatpak updates); detected at runtime via `FLATPAK_ID` |
| Steam, Microsoft Store, Epic, itch, GOG | None (store updates) |

Mechanism:

- **WinSparkle** on Windows. Mature C library, works with any toolkit, reads a Sparkle appcast, verifies EdDSA (Ed25519) signatures on the download, and runs our signed NSIS installer silently (`/S`). Not Qt Installer Framework: its maintenance tool is a second app with its own UI, it does not fit winget, and it would replace the installer we already need. Not a hand-rolled updater: download, verify, elevate and replace-while-running is where updaters get security bugs.
- **Feeds** on GitHub Pages, one per channel: `https://h3rb.github.io/AwesomeCam/appcast/stable.xml` and `beta.xml`. Not the Releases "latest" URL, which cannot serve a beta feed. Each entry carries the version, the installer URL on GitHub Releases, its EdDSA signature, minimum OS and the release-notes URL.
- **Linux notify-only** reads the same feed for the version number and opens the release page. An apt repository can replace this later; Flathub is the long-term answer.

Behaviour:

1. Check at most once a day, and on manual "Check for updates". Users can turn automatic checks off.
2. **Never interrupt a recording.** No update prompt while the recorder process is capturing; never install until the recorder has stopped and the project is saved.
3. Prompt, do not force. "Install on quit" is the default action.
4. The update request sends nothing but the request itself: WinSparkle's system profile reporting stays off. No telemetry rides on updates.
5. A failed signature check aborts the update and says so. No fallback to unsigned.
6. Before 1.0, any release may change the project format; the updater shows the changelog and warns when it does.

## Dependencies

- Qt: the newest Qt 6 release, pinned to an exact version in CI (`QT_VERSION`) and in `THIRD_PARTY_NOTICES.md`. Bump in its own PR, within a month of a new minor release. Minimum supported: 6.8.
- FFmpeg: LGPL shared build only. Windows: a pinned prebuilt from BtbN/FFmpeg-Builds on a release branch (not master), fetched by `scripts/fetch-ffmpeg.ps1` with a SHA-256 check. Bump in its own PR.
- Catch2: fetched by CMake for tests; moves to vcpkg with FFmpeg.

## Where this differs from the dev plan

1. **Changelog source.** The plan generates release notes from Conventional Commits. Commit messages are written for developers and make poor user notes. Use the hand-written `CHANGELOG.md` above; Conventional Commit titles are optional.
2. **Signing.** The plan leads with SignPath Foundation. With Entergalactic LC owning the product and selling paid editions, a certificate in the company's own name (Azure Artifact Signing) is the better fit.
3. **"Newest Qt".** Track the newest release, but pin the exact version. A wildcard makes builds unreproducible and lets a Qt release break CI overnight.
4. **WSL2 as the Linux target.** It builds and unit-tests Linux binaries, nothing more. Capture, portal and GPU work need a real Linux install.
5. **Nightlies** stay as CI artifacts, not GitHub releases, so the Releases page and update feeds only carry real versions.
6. **Venues.** Setapp is macOS-only and GOG rarely lists non-game software; both are parked. AppSumo needs something to sell (codes, a paid tier) and is a business decision, not a packaging task.
