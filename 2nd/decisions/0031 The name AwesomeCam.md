# 0031 The name AwesomeCam

Date: 2026-12-07. Status: accepted.

## Context

The app was called CamAwesome. The owner renamed it AwesomeCam, and the GitHub repository with it. Nothing had been released yet, so no installed copy, winget entry or store listing carries the old name.

## Decision

- Everything that carries the name follows it: the executables (`awesomecam.exe`, `awesomecam-cli.exe`, `awesomecam-launcher.exe`), the C++ namespace and include paths (`awesomecam::`, `awesomecam/...`), CMake targets and options (`AWESOMECAM_*`), the agent socket (`awesomecam-agent`), the data folder (`%APPDATA%\AwesomeCam`), the settings (`HKCU\Software\AwesomeCam\AwesomeCam`), the packages, the winget ID (`EntergalacticLC.AwesomeCam`) and the NSIS uninstall key (`AwesomeCam`). The rule in [[decisions/0005 Distribution layout and local secrets|0005]] that the winget ID and uninstall key never change applies from the first release; this rename comes before it.
- Projects save as `.awesomecam` with the format `awesomecam-project/0`. Files the app wrote as CamAwesome still open: `.camawesome` projects, and the `camawesome-project/0`, `camawesome-journal/0` (crash recovery) and `camawesome-input/0` (a recording's clicks and keys) formats (`core/Formats.hpp`).
- On first start, settings and the data folder (autosaves, plugins, speech and vision models, crash reports) move over from `%APPDATA%\CamAwesome`, and from the older `%APPDATA%\Entergalactic LC\CamAwesome` (`app/PortableMode.hpp`, `kOldPlaces`). A portable copy's `data` folder stays where it is; its settings file moves from `settings/CamAwesome/CamAwesome.ini`.
- The dated logs in `log/` keep the old name, as the record of what happened then.

## Consequences

- An agent set up with the old `camawesome-cli` path, or the old socket name, needs the new one.
- The name is clearly apart from Camtasia's: different words, and the product's word order puts "Awesome" first.
- Local folder names on the development machine (`CanAwesome`) are not part of the product and stay.
