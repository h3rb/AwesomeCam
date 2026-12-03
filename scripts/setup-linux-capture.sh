#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Entergalactic LC
# SPDX-License-Identifier: GPL-3.0-or-later
# Runtime pieces for testing Linux capture (spike 3) on Ubuntu 24.04, native or WSL2:
# PipeWire and WirePlumber, the ScreenCast portal for two compositors (GNOME and sway),
# VA-API drivers and tools, and ffprobe for checking recordings.
# A normal Ubuntu GNOME desktop already has most of these; WSL2 has none of them.
# Build-only dependencies stay in setup-linux.sh.
# Usage: bash scripts/setup-linux-capture.sh
set -euo pipefail

sudo apt-get update
sudo apt-get install -y --no-install-recommends \
    libavfilter-dev libdrm-dev \
    pipewire pipewire-bin wireplumber \
    xdg-desktop-portal xdg-desktop-portal-gnome xdg-desktop-portal-wlr \
    gnome-shell sway \
    mesa-va-drivers vainfo ffmpeg

echo "Done. Test desktop: scripts/linux-test-desktop.sh (WSL2, CI); natively, log in to GNOME."
