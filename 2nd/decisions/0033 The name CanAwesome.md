# 0033 The name CanAwesome

Date: 2026-12-09. Status: accepted. Supersedes [[decisions/0031 The name AwesomeCam|0031]].

## Context

The app was called CamAwesome, then AwesomeCam ([[decisions/0031 The name AwesomeCam|0031]]). The owner renamed it CanAwesome and said this is the last rename. Nothing has been released yet, so no installed copy, winget entry or store listing carries an old name. The owner's story of the name is in the README, in their words.

## Decision

- Everything that carries the name follows it: the executables (`canawesome.exe`, `canawesome-cli.exe`, `canawesome-launcher.exe`, and `CanAwesome.exe` at the top of the portable ZIP), the C++ namespace and include paths (`canawesome::`, `canawesome/...`), CMake targets and options (`CANAWESOME_*`), the agent socket (`canawesome-agent`), the data folder (`%APPDATA%\CanAwesome`), the settings (`HKCU\Software\CanAwesome\CanAwesome`), the packages, the winget ID (`EntergalacticLC.CanAwesome`), the NSIS uninstall key (`CanAwesome`), the window titles and the vault. The rule in [[decisions/0005 Distribution layout and local secrets|0005]] that the winget ID and uninstall key never change applies from the first release.
- Projects save as `.canawesome` with the format `canawesome-project/0`. Files from either older name still open: `.awesomecam` and `.camawesome` projects, and the `awesomecam-` and `camawesome-` project, journal (crash recovery) and input (a recording's clicks and keys) formats (`core/Formats.hpp`).
- On first start, settings and the data folder move over from `%APPDATA%\AwesomeCam`, then `%APPDATA%\CamAwesome`, then `%APPDATA%\Entergalactic LC\CamAwesome`, newest first (`app/PortableMode.hpp`, `kOldPlaces`).
- The GitHub repository is renamed to `h3rb/CanAwesome` by the owner, in its settings; links in the repo use that name.
- The dated logs in `log/` and decision 0031 keep the old names, as the record of what happened then.

## Consequences

- An agent set up with the old `awesomecam-cli` path, or the old socket name, needs the new one.
- Build folders made before the rename hold old target names; delete them and configure again.
