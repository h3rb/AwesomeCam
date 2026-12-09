# Distribution

Where CanAwesome ships and how each venue is configured. Build-side packaging (installers, archives, winget manifests) is in [`../packaging/`](../packaging/README.md).

## Layout

| Path | Tracked | Holds |
|---|---|---|
| `venues/<venue>/` | Yes | Venue README (status, requirements, steps) and config templates with `{{PLACEHOLDER}}` values |
| `secrets.example/` | Yes | One `*.env.example` per venue: every variable name, no values |
| `secrets/` | **No** (gitignored) | Real values: keys, app and depot IDs, account names, certificates, partner contracts |

Copy what you need: `distribution/secrets.example/steam.env.example` → `distribution/secrets/steam.env`, then fill it in. Scripts read `distribution/secrets/<venue>.env` locally, or the same names from CI secrets.

## Rules

- No real value is ever committed, including IDs that look harmless. Templates use placeholders only.
- Signing certificates (`.pfx`, `.p12`), Steam sentry files (`ssfn*`), `config.vdf` and `.env` files are ignored anywhere in the repo, not only here.
- One venue, one folder. A venue's README states its status first: **Active**, **Planned** or **Not a fit**.
- Store builds are configured with `-DCANAWESOME_CHANNEL=<venue>`, which compiles the self-updater out. The store updates the app.

## Venues

| Venue | Status | Channel flag | Updates via |
|---|---|---|---|
| [GitHub Releases](venues/github-releases/README.md) | Active (primary until 1.0) | `github` | In-app updater |
| [winget](venues/winget/README.md) | Active | `winget` | winget, in-app updater |
| [Steam](venues/steam/README.md) | Planned | `steam` | Steam |
| [Microsoft Store](venues/microsoft-store/README.md) | Planned | `msstore` | Store |
| [itch.io](venues/itch/README.md) | Planned | `itch` | itch app (butler) |
| [Epic Games Store](venues/epic/README.md) | Planned | `epic` | Epic launcher |
| [Flathub](venues/flathub/README.md) | Planned (after 0.3) | `github` build, Flatpak-sandboxed | Flatpak |
| [GOG](venues/gog/README.md) | Not a fit yet | `gog` | GOG Galaxy |
| [AppSumo](venues/appsumo/README.md) | Business decision needed | n/a | n/a |
| [Setapp](venues/setapp/README.md) | Not a fit (macOS only) | n/a | n/a |
