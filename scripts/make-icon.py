# SPDX-FileCopyrightText: 2026 Entergalactic LC
# SPDX-License-Identifier: GPL-3.0-or-later
"""Draws CamAwesome's app icon (a placeholder until there is a designed one) and writes
src/app/icon/camawesome.ico (16 to 256 px) and src/app/icon/camawesome-256.png.

The picture matches the notification-area icon: a light ring with a red recording dot, here on a dark
rounded square. Run with Python 3 and Pillow:  python scripts/make-icon.py
"""
from pathlib import Path

from PIL import Image, ImageDraw

BIG = 1024
SIZES = [16, 20, 24, 32, 40, 48, 64, 128, 256]
OUT = Path(__file__).resolve().parent.parent / "src" / "app" / "icon"


def draw(size: int) -> Image.Image:
    """The icon at `size` px, drawn 4x larger and scaled down for smooth edges."""
    s = size * 4 if size < 256 else BIG
    img = Image.new("RGBA", (s, s), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    # Small sizes use the whole square, so the ring stays readable at 16 px.
    pad = 0 if size <= 24 else s * 0.04
    radius = s * 0.22
    # Background: a dark rounded square with a faint top-to-bottom gradient.
    grad = Image.new("RGBA", (s, s))
    gd = ImageDraw.Draw(grad)
    top, bottom = (52, 52, 60), (20, 20, 23)
    for y in range(s):
        k = y / (s - 1)
        gd.line([(0, y), (s, y)], fill=tuple(int(top[i] + (bottom[i] - top[i]) * k) for i in range(3)) + (255,))
    mask = Image.new("L", (s, s), 0)
    ImageDraw.Draw(mask).rounded_rectangle([pad, pad, s - pad, s - pad], radius=radius, fill=255)
    img.paste(grad, (0, 0), mask)
    # The ring (a lens) and the red dot (recording).
    c = s / 2
    ring_r = s * (0.33 if size > 24 else 0.36)
    ring_w = s * (0.065 if size > 24 else 0.10)
    d.ellipse([c - ring_r, c - ring_r, c + ring_r, c + ring_r], outline=(232, 232, 236, 255), width=int(ring_w))
    dot_r = s * (0.19 if size > 24 else 0.20)
    d.ellipse([c - dot_r, c - dot_r, c + dot_r, c + dot_r], fill=(255, 77, 77, 255))
    return img.resize((size, size), Image.LANCZOS)


def main() -> None:
    OUT.mkdir(parents=True, exist_ok=True)
    images = [draw(n) for n in SIZES]
    images[-1].save(OUT / "camawesome-256.png")
    images[-1].save(OUT / "camawesome.ico", sizes=[(n, n) for n in SIZES], append_images=images[:-1])
    print("wrote", OUT / "camawesome.ico", "and", OUT / "camawesome-256.png")


if __name__ == "__main__":
    main()
