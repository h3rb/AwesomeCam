# 0006 Ownership by Entergalactic LC

- Status: Accepted
- Date: 2026-12-02

## Context

The project needs a named owner for copyright notices, installers, store accounts and package manifests.

## Decision

- Copyright holder: **Entergalactic LC, a Wyoming limited liability company**.
- Team credit: **CanAwesome Team**. A credit, not a legal entity; never used alone in a copyright line.
- Notice form: `Copyright (C) 2026 Entergalactic LC`. Source files carry `SPDX-FileCopyrightText: 2026 Entergalactic LC`.
- Store, signing and package-manager accounts are opened in the company's name.

## Consequences

- `NOTICE.md`, `README.md`, `docs/`, the Windows version resource, the installer, winget manifests and CPack metadata name Entergalactic LC as publisher.
- License and CLA: see [[decisions/0008 GPL-3.0-or-later with CLA Assistant|0008]].
- Code signing in the company's name (Azure Artifact Signing) is preferred over SignPath Foundation, whose certificate names SignPath. See [[decisions/0007 Release, signing and update standards|0007]].
