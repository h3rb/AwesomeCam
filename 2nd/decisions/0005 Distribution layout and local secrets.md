# 0005 Distribution layout and local secrets

- Status: Accepted
- Date: 2026-12-02

## Context

CanAwesome will ship on GitHub Releases (primary until an official release), winget, and paid or free store editions (Steam, Microsoft Store, Epic, itch.io, possibly others). Each venue has config worth tracking and credentials that must never be committed.

## Decision

- `packaging/`: build-side artifacts (CPack NSIS, ZIP, TGZ and DEB; winget manifest templates; desktop file).
- Windows installer: **NSIS through CPack**, Friend's choice over Inno Setup (2026-12-02). One packaging tool for every format. Per-machine, elevated, uninstalls the old version before installing. winget `InstallerType: nullsoft`.
- `distribution/venues/<venue>/`: one folder per venue with a README stating status (Active, Planned, Not a fit) and templates using `{{PLACEHOLDER}}` values.
- `distribution/secrets.example/`: tracked `*.env.example` files naming every variable, no values.
- `distribution/secrets/`: gitignored entirely. Real keys, IDs, accounts, certificates.
- `.gitignore` also blocks secret material anywhere: `*.env`, `.env.*`, `*.pfx`, `*.p12`, `*.key`, `*.pem`, `ssfn*`, `config.vdf` and similar. Verified with `git check-ignore` and `git add --dry-run` on 2026-12-02.
- Channel flag `CANAWESOME_CHANNEL` (dev, github, winget, steam, msstore, epic, gog, itch) is fixed at build time; store channels compile the self-updater out.
- winget package ID `EntergalacticLC.CanAwesome`; NSIS uninstall registry key `CanAwesome` (`CPACK_PACKAGE_INSTALL_REGISTRY_KEY`, the winget `ProductCode`). Neither ever changes.

## Consequences

- Venues parked: Setapp (macOS only), GOG (rarely lists non-game software). AppSumo needs a business decision on what a code unlocks.
- CI uses repository secrets with the same names as the `.env` files.
