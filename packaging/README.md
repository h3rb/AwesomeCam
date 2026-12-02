# Packaging

Build-side packaging: how binaries become installable artifacts. Venue-specific store configuration lives in [`../distribution/`](../distribution/README.md).

| Source | Produces | Built by |
|---|---|---|
| CPack NSIS (`cmake/Packaging.cmake`) | `CamAwesome-<ver>-windows-x64-setup.exe` | `scripts/package-windows.ps1` |
| CPack ZIP | `CamAwesome-<ver>-windows-x64-portable.zip` | same |
| CPack TGZ and DEB | `CamAwesome-<ver>-linux-x86_64.tar.gz`, `CamAwesome-<ver>-linux-amd64.deb` | `cpack` in the Linux build dir |
| `linux/camawesome.desktop` | Desktop entry (install rule pending an icon) | – |
| `winget/templates/` | winget manifests (`EntergalacticLC.CamAwesome`) | `scripts/winget-manifest.ps1` |

File names per generator: `cmake/CPackProjectConfig.cmake.in`.

Rules:

- The NSIS uninstall registry key (`CPACK_PACKAGE_INSTALL_REGISTRY_KEY = CamAwesome`, the winget `ProductCode`) and the winget `PackageIdentifier` never change.
- The installer is per-machine and asks for admin rights (CPack's NSIS template). It uninstalls the previous version before installing, silently under `/S`.
- Every artifact name carries the full version. Every release ships `SHA256SUMS-*.txt`.
- Qt stays dynamically linked (LGPLv3). The `.deb` bundles Qt under its install prefix because distro Qt is too old.
- Pre-releases go to GitHub Releases only, never winget.

If the stock CPack NSIS template stops being enough (per-user installs, signing the embedded uninstaller), copy `NSIS.template.in` from CMake's `Modules/Internal/CPack/` into `packaging/windows/` and point `CMAKE_MODULE_PATH` at it.

Release flow: [docs/dev/standards.md](../docs/dev/standards.md#releases).
