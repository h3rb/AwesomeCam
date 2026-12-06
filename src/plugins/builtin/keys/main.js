// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
// A keyboard shortcut as key caps joined by "+" on a panel, popping up quickly so it keeps pace with the action.

function render(time, p) {
    const appear = Math.min(1, Math.max(0, time / 0.12));
    if (appear <= 0) return [];
    const scale = 0.85 + 0.15 * appear;
    const size = p.size * scale;
    const keys = String(p.keys).split(" + ").filter(k => k.length > 0);
    if (keys.length === 0) return [];
    // Widths estimated from the text (the host measures text only when it draws it).
    const pad = size * 0.5;
    const capH = size * 1.6;
    const plusW = size * 0.9;
    const widths = keys.map(k => Math.max(k.length * size * 0.6, size * 0.75) + pad * 2);
    const total = widths.reduce((a, b) => a + b, 0) + plusW * (keys.length - 1);
    const top = p.y - capH / 2;
    let x = p.x - total / 2;
    // One panel behind it all, so the "+" reads over any picture, and lighter caps on it.
    const margin = size * 0.3;
    const out = [{ type: "rect", x: x - margin, y: top - margin, w: total + margin * 2, h: capH + margin * 2, radius: size * 0.45,
                   fill: p.background, opacity: appear }];
    keys.forEach((k, i) => {
        if (i > 0) {
            out.push({ type: "text", x: x + plusW / 2, y: top + size * 1.12, text: "+", size, fill: p.color, bold: true, opacity: appear });
            x += plusW;
        }
        out.push({ type: "rect", x, y: top, w: widths[i], h: capH, radius: size * 0.3, fill: "#ffffff2e", opacity: appear });
        out.push({ type: "text", x: x + widths[i] / 2, y: top + size * 1.12, text: k, size, fill: p.color, bold: true, opacity: appear });
        x += widths[i];
    });
    return out;
}
