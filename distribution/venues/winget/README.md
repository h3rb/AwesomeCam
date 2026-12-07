# winget

Status: **Active** from the first stable release.

- Package identifier: `EntergalacticLC.AwesomeCam`. Never change it.
- Manifests: templates in `packaging/winget/templates/`, rendered by `scripts/winget-manifest.ps1`.
- Stable releases only. winget-pkgs moderators review every version; expect hours to days.

## Per release

1. Publish the GitHub Release (installer asset must be final; its hash goes into the manifest).
2. `scripts\winget-manifest.ps1 -Version X.Y.Z -Installer <setup.exe> -Validate` (license defaults to `GPL-3.0-or-later`). It writes the manifests to `build\winget\manifests\e\EntergalacticLC\AwesomeCam\X.Y.Z` and runs `winget validate` on them.
3. Read the rendered manifests once: description, tags and URLs.
4. `winget install --manifest <same dir>` in a clean VM or Windows Sandbox.
5. `wingetcreate submit <same dir> --token $env:WINGET_GITHUB_TOKEN`

After the first accepted submission, step 2 to 5 can be replaced by `wingetcreate update EntergalacticLC.AwesomeCam --version X.Y.Z --urls <url> --submit` in the release workflow.

Secrets: `WINGET_GITHUB_TOKEN` (classic token, `public_repo` scope) in `distribution/secrets/winget.env`.
