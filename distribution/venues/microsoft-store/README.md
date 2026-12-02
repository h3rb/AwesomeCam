# Microsoft Store

Status: **Planned** (paid or free edition).

- Partner Center account in Entergalactic LC's name (company account, not individual).
- Two routes:
  - **MSIX** (preferred): Store signs it, Store updates it, no SmartScreen. Needs an MSIX packaging step (`makeappx`) from the staged install; Qt apps work unpackaged-style inside MSIX with full trust.
  - **Win32 installer listing**: submit the NSIS installer URL. Simpler, but the app must not self-update and the installer must be signed by us.
- Build with `-DCAMAWESOME_CHANNEL=msstore`: self-updater compiled out. Store policy forbids self-updating Store apps.
- Package identity (name, publisher CN, publisher display name) comes from Partner Center after the name is reserved. Not secret, but kept in `distribution/secrets/msstore.env` until public.

Secrets: Partner Center tenant, client ID and secret for submission API automation.
