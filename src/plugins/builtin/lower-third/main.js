// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
// Lower third: an accent stripe, then a bar with a name and a line under it, sliding in from the left.

function easeOutCubic(t) {
    return 1 - Math.pow(1 - t, 3);
}

function render(time, p) {
    const stripeIn = Math.min(1, Math.max(0, time / 0.25));
    if (stripeIn <= 0) return [];
    const barIn = easeOutCubic(Math.min(1, Math.max(0, (time - 0.1) / 0.5)));
    const text = String(p.text);
    const sub = String(p.subtitle || "");
    const subSize = p.size * 0.6;
    const pad = p.size * 0.5;
    const stripe = Math.max(6, p.size * 0.16);
    const w = Math.max(text.length * p.size * 0.56, sub.length * subSize * 0.52) + pad * 2;
    const h = p.size * 1.4 + (sub ? subSize * 1.3 : 0);
    const out = [];
    // The stripe drops in first; the bar unrolls from behind it.
    out.push({ type: "rect", x: p.x, y: p.y, w: stripe, h: h * easeOutCubic(stripeIn), fill: p.color });
    if (barIn <= 0) return out;
    const bx = p.x + stripe;
    const shown = w * barIn;
    out.push({ type: "rect", x: bx, y: p.y, w: shown, h, fill: p.background });
    // Text follows the bar's edge in, and is drawn once there is room for it.
    const tx = bx + pad - (1 - barIn) * w * 0.4;
    const opacity = Math.max(0, (barIn - 0.4) / 0.6);
    if (opacity > 0) {
        out.push({ type: "text", font: p.font, x: tx, y: p.y + p.size * 1.05, text, size: p.size, fill: p.textColor, bold: true, align: "left", opacity });
        if (sub) out.push({ type: "text", font: p.font, x: tx, y: p.y + p.size * 1.25 + subSize * 1.0, text: sub, size: subSize, fill: p.textColor, align: "left", opacity: opacity * 0.85 });
    }
    return out;
}
