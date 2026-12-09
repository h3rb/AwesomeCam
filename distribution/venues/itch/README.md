# itch.io

Status: **Planned**. Good fit for the game-maker audience; supports pay-what-you-want.

- Upload with [butler](https://itch.io/docs/butler/): `butler push <dir> {{ITCH_USER}}/canawesome:<channel>`.
- Channels: `windows`, `linux`, plus `windows-beta`, `linux-beta`. butler derives the version from `--userversion X.Y.Z`.
- Build with `-DCANAWESOME_CHANNEL=itch`: self-updater compiled out; the itch app patches installs.
- `.itch.toml.template` tells the itch app which executable to launch.

Secrets: `BUTLER_API_KEY`, `ITCH_USER` in `distribution/secrets/itch.env`.
