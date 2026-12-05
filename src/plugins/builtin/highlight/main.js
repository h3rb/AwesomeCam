// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
// Highlight: dims everything outside a rectangle and outlines it. Fades in over a quarter second.

function render(time, p) {
    const k = Math.min(1, Math.max(0, time / 0.25));
    if (k <= 0) return [];
    const W = 1920, H = 1080;
    const x = Math.max(0, Math.min(W, p.x)), y = Math.max(0, Math.min(H, p.y));
    const r = Math.max(x, Math.min(W, p.x + p.w)), b = Math.max(y, Math.min(H, p.y + p.h));
    const a = Math.round(Math.max(0, Math.min(1, p.dim)) * 255).toString(16).padStart(2, "0");
    const shade = "#000000" + a;
    const out = [];
    // Four bands around the rectangle, so the inside stays untouched.
    if (y > 0) out.push({ type: "rect", x: 0, y: 0, w: W, h: y, fill: shade, opacity: k });
    if (b < H) out.push({ type: "rect", x: 0, y: b, w: W, h: H - b, fill: shade, opacity: k });
    if (x > 0) out.push({ type: "rect", x: 0, y, w: x, h: b - y, fill: shade, opacity: k });
    if (r < W) out.push({ type: "rect", x: r, y, w: W - r, h: b - y, fill: shade, opacity: k });
    out.push({ type: "rect", x, y, w: r - x, h: b - y, radius: 6, stroke: p.color, strokeWidth: 4, opacity: k });
    return out;
}
