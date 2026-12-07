# GitHub Releases

Status: **Active**. Primary channel until 1.0.

- Repo: `h3rb/AwesomeCam`. Releases are drafted by `.github/workflows/release.yml` on a `v*` tag and published by a person.
- Assets per release: Windows setup `.exe`, Windows portable `.zip`, Linux `.tar.gz` and `.deb`, `SHA256SUMS-*.txt`.
- Pre-releases (`-beta.N`, `-rc.N`) are marked pre-release and never reach winget.
- The in-app updater reads the update feed published with each release (see [standards](../../../docs/dev/standards.md#auto-updates)).

Secrets: none beyond the workflow's `GITHUB_TOKEN`. A personal token for local `gh release` use goes in `distribution/secrets/github.env`.
