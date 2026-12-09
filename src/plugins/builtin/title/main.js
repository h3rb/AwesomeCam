// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
// Title card: a heading and an optional line under it, on a soft panel, rising and fading in.

function easeOutCubic(t) {
    return 1 - Math.pow(1 - t, 3);
}

function render(time, p) {
    const appear = Math.min(1, Math.max(0, time / 0.6));
    if (appear <= 0) return [];
    const e = easeOutCubic(appear);
    const rise = (1 - e) * p.size * 0.4;
    const opacity = e;
    const text = String(p.text);
    const sub = String(p.subtitle || "");
    const subSize = p.size * 0.4;
    // Width estimated from the text (the host measures text only when it draws it).
    const w = Math.max(text.length * p.size * 0.56, sub.length * subSize * 0.52) + p.size * 1.2;
    const h = p.size * 1.5 + (sub ? subSize * 1.6 : 0);
    const top = p.y - h / 2 + rise;
    const out = [];
    out.push({ type: "rect", x: p.x - w / 2, y: top, w, h, radius: p.size * 0.2, fill: p.background, opacity });
    out.push({ type: "text", font: p.font, x: p.x, y: top + p.size * 1.08, text, size: p.size, fill: p.color, bold: true, opacity });
    if (sub) out.push({ type: "text", font: p.font, x: p.x, y: top + p.size * 1.3 + subSize * 1.05, text: sub, size: subSize, fill: p.color, opacity: opacity * 0.85 });
    return out;
}
