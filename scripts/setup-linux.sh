#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Entergalactic LC
# SPDX-License-Identifier: GPL-3.0-or-later
# Installs build dependencies on Ubuntu 24.04 / Debian 13 (native or WSL2).
# Qt comes from download.qt.io via scripts/install-qt.py, not apt: Ubuntu 24.04 ships Qt 6.4.
# Usage: bash scripts/setup-linux.sh [qt-version]
set -euo pipefail

QT_VERSION="${1:-6.12.1}"
QT_DIR="$HOME/Qt"
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"

sudo apt-get update
sudo apt-get install -y --no-install-recommends \
    build-essential cmake ninja-build clang lld pkg-config git rsync python3 p7zip-full \
    libgl1-mesa-dev libegl1-mesa-dev libvulkan-dev \
    libxkbcommon-dev libxkbcommon-x11-dev libxcb-cursor0 libfontconfig1-dev libfreetype-dev \
    libxcb-icccm4 libxcb-keysyms1 libxcb-shape0 libxcb-xkb1 libxcb-render-util0 libxcb-image0 \
    libwayland-dev libpipewire-0.3-dev libglib2.0-dev libva-dev libjpeg-turbo8-dev \
    libavcodec-dev libavformat-dev libavutil-dev libswscale-dev libswresample-dev

QT_ROOT_DIR="$(python3 "$HERE/install-qt.py" "$QT_VERSION" linux_gcc_64 "$QT_DIR" qtshadertools | tail -n 1)"

cat > "$HOME/.awesomecam-env" <<EOF
export QT_ROOT_DIR="$QT_ROOT_DIR"
export PATH="\$QT_ROOT_DIR/bin:\$PATH"
EOF
echo "Done. Qt at $QT_ROOT_DIR. scripts/build-wsl.ps1 sources ~/.awesomecam-env automatically."
