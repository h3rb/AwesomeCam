# Steam

Status: **Planned** (paid edition).

- Category: Software, not Game. Requires a Steamworks partner account in Entergalactic LC's name and the per-app fee.
- Build with `-DAWESOMECAM_CHANNEL=steam`: self-updater compiled out. Steam handles updates.
- Do not apply the Steam DRM wrapper. It wraps the executable and conflicts with the LGPL right to replace Qt libraries; it also adds nothing for an open-source app.
- Depots: one Windows, one Linux. Steam Linux Runtime container is optional; test before enabling.
- Betas map to Steam beta branches (`beta`, `rc`). Never set a beta branch live as default.

## Files

| File | Purpose |
|---|---|
| `app_build.vdf.template` | App build script for `steamcmd +run_app_build` |
| `depot_build_windows.vdf.template` | Windows depot content mapping |
| `depot_build_linux.vdf.template` | Linux depot content mapping |

Placeholders (`{{STEAM_APP_ID}}`, depot IDs, content root) are filled from `distribution/secrets/steam.env`. Render into `build/steam/`, never into this folder.

## Upload

```powershell
steamcmd +login $env:STEAM_BUILD_ACCOUNT +run_app_build E:\path\to\build\steam\app_build.vdf +quit
```

Use a dedicated build account with Steam Guard, not a personal account. Its sentry and `config.vdf` files stay out of the repo (ignored globally). Local Steamworks SDK path goes in `STEAMWORKS_SDK_DIR`.
