# Contributing to CanAwesome

CanAwesome is GPL-3.0-or-later software owned by Entergalactic LC and built by the CanAwesome Team.

## Before your first pull request

1. **Sign the CLA.** On your first pull request, the CLA Assistant bot comments with a link. Sign in with GitHub and accept the [Contributor License Agreement](CLA.md). The PR cannot merge until you do. You keep your copyright; you license your contribution to Entergalactic LC, including the right to relicense it. This lets the company sell store editions and change license terms later. Section 7 of the CLA promises the source stays open.
2. Read the [development standards](docs/dev/standards.md) and [build guide](docs/dev/building.md).

## Pull requests

- One issue, one branch, one PR. Keep it small.
- CI must pass on Windows and Linux.
- Add a line to `CHANGELOG.md` under `Unreleased` for anything users will notice.
- Update docs in the same PR when behaviour changes.
- New source files start with:

  ```cpp
  // SPDX-FileCopyrightText: 2026 Entergalactic LC
  // SPDX-License-Identifier: GPL-3.0-or-later
  ```

- Third-party code: say where it came from and its license in the PR. GPL-3.0-compatible licenses only.

## Reporting bugs

Open a GitHub issue with the version (`canawesome-cli --version`), OS, GPU, and steps to reproduce.
