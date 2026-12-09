// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
// Step number: a filled circle with a number in it, for "1, 2, 3" walkthroughs.

function easeOutBack(t) {
    const c1 = 1.70158, c3 = c1 + 1;
    return 1 + c3 * Math.pow(t - 1, 3) + c1 * Math.pow(t - 1, 2);
}

function render(time, p) {
    const appear = Math.min(1, Math.max(0, time / 0.3));
    const scale = easeOutBack(appear);
    const opacity = Math.min(1, appear * 1.5);
    if (opacity <= 0) return [];
    const d = p.size * scale;
    const text = String(p.number);
    return [
        { type: "rect", x: p.x - d / 2 + 3, y: p.y - d / 2 + 5, w: d, h: d, radius: d / 2, fill: "#00000055", opacity },
        { type: "rect", x: p.x - d / 2, y: p.y - d / 2, w: d, h: d, radius: d / 2, fill: p.color, stroke: "#ffffff", strokeWidth: Math.max(2, d * 0.06), opacity },
        { type: "text", font: p.font, x: p.x, y: p.y + d * 0.19, text, size: d * (text.length > 2 ? 0.38 : 0.55), fill: p.textColor, bold: true, opacity },
    ];
}
