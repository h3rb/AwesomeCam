# 0007 Release, signing and update standards

- Status: Accepted (signing provider pending)
- Date: 2026-12-02

## Context

Releases go to GitHub Releases and winget first, then stores. The process, version rules and update mechanism need fixing before the first public build. Full rules: `docs/dev/standards.md`.

## Decision

- SemVer; the version lives only in the root `CMakeLists.txt`. Tags `vX.Y.Z[-beta.N|-rc.N]`. The release workflow checks tag, version and changelog agree, then drafts the GitHub Release; a person publishes.
- Hand-written `CHANGELOG.md` (Keep a Changelog), one user-facing line per PR. Not generated from commits (differs from the dev plan).
- Channels: nightly as CI artifacts, beta as GitHub pre-releases and store beta branches, stable everywhere. winget stable only.
- Signing: Authenticode with timestamp. Recommended provider Azure Artifact Signing in Entergalactic LC's name; SignPath Foundation as fallback. Linux checksums signed with minisign.
- Updates: WinSparkle with EdDSA-signed appcasts on GitHub Pages for `github` and `winget` Windows builds; notify-only on Linux packages; none in store or Flatpak builds. Never prompt or install during a recording; no telemetry on update checks.

## Consequences

- Signing account to be opened (#question: Azure organization validation for a new LLC).
- GitHub Pages must be enabled to host the update feeds before the updater ships.
- The updater is built in the milestone that ships the first public binary, not before.
