# Packaging

Build-side packaging: how binaries become installable artifacts. Venue-specific store configuration lives in [`../distribution/`](../distribution/README.md).

| Source | Produces | Built by |
|---|---|---|
| CPack NSIS (`cmake/Packaging.cmake`) | `AwesomeCam-<ver>-windows-x64-setup.exe` | `scripts/package-windows.ps1` |
| CPack ZIP | `AwesomeCam-<ver>-windows-x64-portable.zip`: no install, `AwesomeCam.exe` at the top, portable mode on | same |
| CPack TGZ and DEB | `AwesomeCam-<ver>-linux-x86_64.tar.gz`, `AwesomeCam-<ver>-linux-amd64.deb` | `cpack` in the Linux build dir |
| `linux/awesomecam.desktop` | Desktop entry (install rule pending an icon) | – |
| `winget/templates/` | winget manifests (`EntergalacticLC.AwesomeCam`) | `scripts/winget-manifest.ps1` |

File names per generator: `cmake/CPackProjectConfig.cmake.in`.

## Portable ZIP

Unzip anywhere, including a USB stick, and run `AwesomeCam.exe`. Nothing is installed and nothing is written to the registry.

- `AwesomeCam.exe` at the top is a small launcher (`src/launcher/`) that starts `bin\awesomecam.exe` with the same arguments. Only the ZIP carries it; `cmake/PortableZip.cmake` adds it while CPack stages the ZIP.
- `portable.txt` beside it turns on portable mode (`src/app/PortableMode.cpp`): settings go to `data\settings\` and the QML cache to `data\cache\`. The app also honours a `portable.txt` next to `awesomecam.exe`. Delete the file to use the user profile instead. If the folder is read-only, the app falls back to the user profile and says so on stderr.
- Recordings go to the folder chosen on the Record tab (default: Videos), not into `data\`.
- The window title ends in "(portable)" while portable mode is on.
- `scripts/package-windows.ps1` also copies the ZIP to `build\portable-latest\` and unzips it into `build\portable-test-latest\` for review, keeping that folder's `data\` across rebuilds (`-NoTestCopy` skips both).
- A single self-contained `.exe` is not offered: Qt and FFmpeg stay separate DLLs so users can replace them (LGPLv3).

Rules:

- The NSIS uninstall registry key (`CPACK_PACKAGE_INSTALL_REGISTRY_KEY = AwesomeCam`, the winget `ProductCode`) and the winget `PackageIdentifier` never change.
- The installer is per-machine and asks for admin rights (CPack's NSIS template). It uninstalls the previous version before installing, silently under `/S`.
- Every artifact name carries the full version. Every release ships `SHA256SUMS-*.txt`.
- Qt stays dynamically linked (LGPLv3). The `.deb` bundles Qt under its install prefix because distro Qt is too old.
- Pre-releases go to GitHub Releases only, never winget.

If the stock CPack NSIS template stops being enough (per-user installs, signing the embedded uninstaller), copy `NSIS.template.in` from CMake's `Modules/Internal/CPack/` into `packaging/windows/` and point `CMAKE_MODULE_PATH` at it.

Release flow: [docs/dev/standards.md](../docs/dev/standards.md#releases).
