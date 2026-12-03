# Building CamAwesome

## Toolchains

| | Windows | Linux (native or WSL2) |
|---|---|---|
| Compiler | MSVC from Visual Studio 2022 or 2026 (C++ x64 tools) | GCC 13+ or Clang 18+ |
| CMake | 3.28+ (Visual Studio bundles one) | 3.28+ (`apt install cmake` on Ubuntu 24.04) |
| Generator | Ninja (Visual Studio bundles one) | `ninja-build` |
| Qt | 6.8 minimum; CI pins 6.12.1. `python scripts/install-qt.py 6.12.1 win64_msvc2022_64 C:\Qt` | `scripts/setup-linux.sh` (runs `install-qt.py` for `linux_gcc_64`). Ubuntu's apt Qt (6.4) is too old |
| Installer | NSIS 3 (packaging only; `winget install NSIS.NSIS`) | – |

`scripts/install-qt.py` downloads the prebuilt kit from download.qt.io and checks each archive's SHA-1. It replaces aqtinstall, whose 3.3.0 release cannot read the Qt 6.12 Windows repository layout; CI uses it too (`.github/actions/install-qt`). The Qt online installer works as well but needs a Qt account.

Point CMake at Qt with `QT_ROOT_DIR` (the kit folder, e.g. `C:\Qt\6.12.1\msvc2022_64`). The presets pass it as `CMAKE_PREFIX_PATH`.

## Presets

| Preset | Builds |
|---|---|
| `windows-msvc-debug`, `windows-msvc-release` | Everything, Windows |
| `linux-gcc-debug`, `linux-gcc-release`, `linux-clang-debug`, `linux-clang-release` | Everything, Linux |
| `core-only` | Core, CLI and tests with the host compiler. No Qt needed |

Release presets use `RelWithDebInfo` so crash dumps resolve.

## Windows

```powershell
scripts\build.ps1 -Preset windows-msvc-debug
```

The script enters the newest Visual Studio developer shell, then configures, builds and runs tests. `-Install` stages to `build/<preset>/stage` with Qt deployed next to the executable.

## Linux through WSL2

Once, inside the distro:

```bash
bash /mnt/e/Experiments/CanAwesome/scripts/setup-linux.sh
```

Then from Windows:

```powershell
scripts\build-wsl.ps1 -Preset linux-gcc-debug
```

The script syncs the tree to `~/src/CamAwesome` inside the distro and builds there, because building on `/mnt/e` is several times slower.

WSL2 proves the Linux build compiles, links and passes unit tests. It does **not** validate capture: WSLg has no xdg-desktop-portal ScreenCast or real GPU encode path. Capture work needs a real Ubuntu or Debian machine.

## FFmpeg (Windows)

Recording to a file needs an LGPL **shared** FFmpeg build. `scriptsetch-ffmpeg.ps1` downloads the pinned build (BtbN, FFmpeg 9.1 branch, SHA-256 checked) to `third_party/ffmpeg` (git-ignored). To use another build, point `FFMPEG_ROOT` at a folder with `include`, `lib` and `bin`.

```powershell
scriptsetch-ffmpeg.ps1
```

```powershell
scriptsuild.ps1 -Preset windows-msvc-release -ConfigureArgs "-DCAMAWESOME_WITH_FFMPEG=ON"
```

The build copies FFmpeg's DLLs next to `camawesome-cli.exe`. Without FFmpeg, `camawesome-cli capture` still measures capture but cannot write a file. Capture pipeline and the bench: [capture.md](capture.md).

## Options

| Option | Default | Effect |
|---|---|---|
| `CAMAWESOME_CHANNEL` | `dev` | `github`, `winget`, `steam`, `msstore`, `epic`, `gog`, `itch`. Store channels compile the self-updater out |
| `CAMAWESOME_VERSION_SUFFIX` | empty | Pre-release suffix, e.g. `-beta.1` |
| `CAMAWESOME_BUILD_APP` | `ON` | Off builds without Qt |
| `CAMAWESOME_BUILD_TESTS` | `ON` | |
| `CAMAWESOME_WITH_FFMPEG` | `OFF` | Links FFmpeg (LGPL shared build) for hardware encoding. Windows: `third_party/ffmpeg` or `FFMPEG_ROOT` (below) |
| `CAMAWESOME_WARNINGS_AS_ERRORS` | `OFF` | On in CI and release builds |

## Packaging

```powershell
scripts\package-windows.ps1 -Channel github
```

Produces the setup `.exe`, portable `.zip` and `SHA256SUMS-windows.txt` in `build/windows-msvc-release/dist/`. Linux: `cpack -B dist` in the Linux build directory gives `.tar.gz` and `.deb`. Release process: [standards.md § Releases](standards.md#releases).
