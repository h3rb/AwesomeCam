# Epic Games Store

Status: **Planned**. Epic accepts non-game apps through the Epic Games Store publishing portal; listing is reviewed and not guaranteed.

- Developer account in Entergalactic LC's name (Epic Developer Portal).
- Builds upload with BuildPatchTool. No Epic Online Services SDK needed for an app.
- Build with `-DCANAWESOME_CHANNEL=epic`: self-updater compiled out; the launcher updates.
- Epic does not require DRM; ship without it.

Secrets: organization ID, product ID, artifact IDs, BuildPatchTool client ID and secret in `distribution/secrets/epic.env`.
