// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
// Template: what lies behind the pictures of a layout. Its slots hold the pictures, which the app places.

function render(time, p) {
    const opacity = Math.min(1, Math.max(0, time / 0.25));
    const out = [];
    if (p.image) out.push({ type: "image", image: p.image, x: 0, y: 0, w: 1920, h: 1080, opacity });
    else out.push({ type: "rect", x: 0, y: 0, w: 1920, h: 1080, fill: p.background, opacity });
    const slots = Array.isArray(p.slots) ? p.slots : [];
    if (p.style === "comic") {
        // Ben-Day dots: the halftone of cheap 1960s and 70s print, larger toward the bottom right.
        const step = 40;
        for (let y = step / 2; y < 1080; y += step) {
            for (let x = ((y / step) % 2) * step / 2; x < 1920; x += step) {
                const r = 3 + 8 * ((x / 1920) * 0.5 + (y / 1080) * 0.5);
                out.push({ type: "ellipse", x: x - r, y: y - r, w: 2 * r, h: 2 * r, fill: p.accent, opacity: opacity * 0.55 });
            }
        }
        // Inked panel frames, a little larger than each picture.
        for (const s of slots) {
            const b = 10;
            out.push({ type: "rect", x: s.x - b, y: s.y - b, w: s.w + 2 * b, h: s.h + 2 * b, fill: "#111111", opacity });
        }
    } else if (p.style === "film") {
        // Sprocket holes above and below each frame, on black stock.
        for (const s of slots) {
            out.push({ type: "rect", x: s.x - 18, y: s.y - 40, w: s.w + 36, h: s.h + 80, fill: "#050505", opacity });
            const hole = 22, gap = 18;
            for (let x = s.x; x + hole <= s.x + s.w; x += hole + gap) {
                out.push({ type: "rect", x, y: s.y - 30, w: hole, h: 16, radius: 3, fill: "#e8e2d0", opacity });
                out.push({ type: "rect", x, y: s.y + s.h + 14, w: hole, h: 16, radius: 3, fill: "#e8e2d0", opacity });
            }
        }
    }
    return out;
}
