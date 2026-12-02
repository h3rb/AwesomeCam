#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Entergalactic LC
# SPDX-License-Identifier: GPL-3.0-or-later
# Installs build dependencies on Ubuntu 24.04 / Debian 13 (native or WSL2).
# Qt comes from aqtinstall, not apt: Ubuntu 24.04 ships Qt 6.4, below our 6.8 minimum.
# Usage: bash scripts/setup-linux.sh [qt-version]
set -euo pipefail

QT_VERSION="${1:-6.12.1}"
QT_DIR="$HOME/Qt"

sudo apt-get update
sudo apt-get install -y --no-install-recommends \
    build-essential cmake ninja-build clang lld pkg-config git rsync \
    python3-venv pipx \
    libgl1-mesa-dev libegl1-mesa-dev libvulkan-dev \
    libxkbcommon-dev libxkbcommon-x11-dev libxcb-cursor0 libfontconfig1-dev libfreetype-dev \
    libwayland-dev libpipewire-0.3-dev libva-dev \
    libavcodec-dev libavformat-dev libavutil-dev libswscale-dev libswresample-dev

pipx install aqtinstall || pipx upgrade aqtinstall
export PATH="$HOME/.local/bin:$PATH"
aqt install-qt linux desktop "$QT_VERSION" linux_gcc_64 --outputdir "$QT_DIR"

cat > "$HOME/.camawesome-env" <<EOF
export QT_ROOT_DIR="$QT_DIR/$QT_VERSION/gcc_64"
export PATH="\$QT_ROOT_DIR/bin:\$HOME/.local/bin:\$PATH"
EOF
echo "Done. scripts/build-wsl.ps1 sources ~/.camawesome-env automatically."
