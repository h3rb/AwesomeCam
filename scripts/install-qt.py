#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Entergalactic LC
# SPDX-License-Identifier: GPL-3.0-or-later
"""Install a prebuilt Qt 6 desktop kit from download.qt.io, verifying each archive's SHA-1.

Exists because aqtinstall 3.3.0 cannot read the Qt 6.12 Windows repository layout.
Standard library only. Extracts .7z with `7z`/`7zz` if present, else `tar` (Windows' bsdtar reads 7z).

  python scripts/install-qt.py 6.12.1 win64_msvc2022_64 C:\\Qt qtshadertools
  python3 scripts/install-qt.py 6.12.1 linux_gcc_64 ~/Qt qtshadertools

Extra arguments are add-on modules (qtshadertools, ...), installed into the same kit; run again to add one.

Result: <out>/<version>/<kit> (msvc2022_64, gcc_64). Prints that path last; use it as QT_ROOT_DIR.
"""
import hashlib
import shutil
import subprocess
import sys
import tempfile
import urllib.request
import xml.etree.ElementTree as ET
from pathlib import Path

REPO = "https://download.qt.io/online/qtsdkrepository"
HOSTS = {"win64": "windows_x86", "linux": "linux_x64"}
KITS = {"win64_msvc2022_64": "msvc2022_64", "linux_gcc_64": "gcc_64"}
SKIP = ("qtdoc-",)


def fetch(url: str) -> bytes:
    with urllib.request.urlopen(url, timeout=120) as r:
        return r.read()


def updates(version: str, arch: str, name: str) -> tuple[str, ET.Element]:
    vv = version.replace(".", "")
    host = HOSTS[arch.split("_")[0]]
    base = f"{REPO}/{host}/desktop/qt6_{vv}"
    suffix = arch.removeprefix("win64_")
    for folder in (f"qt6_{vv}_{suffix}", f"qt6_{vv}"):  # 6.12+ Windows splits per kit; Linux does not
        try:
            root = ET.fromstring(fetch(f"{base}/{folder}/Updates.xml"))
        except Exception:
            continue
        for pkg in root.iter("PackageUpdate"):
            if pkg.findtext("Name") == name:
                return f"{base}/{folder}", pkg
    sys.exit(f"{name} not found under {base}")


def extract(archive: Path, dest: Path) -> None:
    for tool in ("7z", "7zz"):
        if shutil.which(tool):
            subprocess.run([tool, "x", "-y", "-bd", f"-o{dest}", str(archive)], check=True, stdout=subprocess.DEVNULL)
            return
    subprocess.run(["tar", "-xf", str(archive), "-C", str(dest)], check=True)


def install(version: str, arch: str, name: str, kit: Path) -> None:
    """Download one package's archives, verify them, and merge them into the kit directory."""
    folder, pkg = updates(version, arch, name)
    pver = pkg.findtext("Version")
    archives = [a.strip() for a in (pkg.findtext("DownloadableArchives") or "").split(",") if a.strip()]

    with tempfile.TemporaryDirectory() as tmp:
        stage = Path(tmp) / "stage"
        stage.mkdir()
        for a in archives:
            if a.startswith(SKIP):
                continue
            url = f"{folder}/{name}/{pver}{a}"
            expected = fetch(url + ".sha1").decode().split()[0].lower()
            data = fetch(url)
            actual = hashlib.sha1(data).hexdigest()
            if actual != expected:
                sys.exit(f"SHA-1 mismatch for {a}: {actual} != {expected}")
            path = Path(tmp) / a
            path.write_bytes(data)
            extract(path, stage)
            path.unlink()
            print(f"ok  {a}", flush=True)

        # Archives are either flat or prefixed with <version>/<kit>/; find the kit root.
        marker = min((p for p in stage.rglob("*") if p.is_dir() and p.name in ("bin", "lib", "include")), key=lambda p: len(p.parts), default=None)
        root = marker.parent if marker else stage
        kit.mkdir(parents=True, exist_ok=True)
        for src in root.rglob("*"):
            if src.is_symlink() or src.is_file():  # links first: their targets may have moved already
                dst = kit / src.relative_to(root)
                dst.parent.mkdir(parents=True, exist_ok=True)
                shutil.move(str(src), dst)

    # Loose runtime archives extract at the top level: opengl32sw (Windows) and ICU (Linux).
    for f in kit.glob("opengl32sw.dll"):
        shutil.move(str(f), kit / "bin" / f.name)
    for f in kit.glob("libicu*.so*"):
        shutil.move(str(f), kit / "lib" / f.name)


def main() -> None:
    if len(sys.argv) < 4:
        sys.exit(__doc__)
    version, arch, out = sys.argv[1], sys.argv[2], Path(sys.argv[3]).expanduser()
    modules = sys.argv[4:]
    vv = version.replace(".", "")
    kit = out / version / KITS[arch]
    if not (kit / "lib" / "cmake" / "Qt6").is_dir():
        install(version, arch, f"qt.qt6.{vv}.{arch}", kit)
    for module in modules:
        stamp = kit / f".installed-{module}"
        if stamp.exists():
            continue
        install(version, arch, f"qt.qt6.{vv}.addons.{module}.{arch}", kit)
        stamp.write_text(version + "\n")
    print(kit)


if __name__ == "__main__":
    main()
