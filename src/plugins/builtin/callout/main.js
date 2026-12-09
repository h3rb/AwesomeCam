// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
// Callout: a rounded box with text and an arrow towards a target. Written against the plugin API the
// app's own effects use (src/plugins/include/canawesome/plugins/Plugin.hpp).

function easeOutBack(t) {
    const c1 = 1.70158, c3 = c1 + 1;
    return 1 + c3 * Math.pow(t - 1, 3) + c1 * Math.pow(t - 1, 2);
}

function render(time, p) {
    const appear = Math.min(1, Math.max(0, time / 0.35));
    const scale = easeOutBack(appear);
    const opacity = Math.min(1, appear * 1.5);
    if (opacity <= 0) return [];

    // Box sized from the text (an estimate: the host measures text when it draws it).
    const w = (Math.max(4, p.text.length) * p.size * 0.56 + p.size * 1.4) * scale;
    const h = p.size * 2.0 * scale;
    const bx = p.x - w / 2, by = p.y - h / 2;

    // Arrow from the box edge towards the target, bobbing along its own direction.
    const dx = p.targetX - p.x, dy = p.targetY - p.y;
    const len = Math.hypot(dx, dy) || 1;
    const ux = dx / len, uy = dy / len;
    const bob = Math.sin(time * 5) * 6 * appear;
    const start = Math.min(len * 0.5, Math.hypot(w * ux, h * uy) / 2 + 6);
    const sx = p.x + ux * start, sy = p.y + uy * start;
    const tipX = p.targetX - ux * (12 - bob), tipY = p.targetY - uy * (12 - bob);
    const head = 22 * scale;
    const baseX = tipX - ux * head, baseY = tipY - uy * head;
    const nx = -uy * head * 0.6, ny = ux * head * 0.6;

    return [
        { type: "rect", x: bx + 6, y: by + 8, w, h, radius: h * 0.3, fill: "#00000055", opacity },
        { type: "line", x: sx, y: sy, x2: baseX, y2: baseY, width: 8 * scale, stroke: p.color, opacity },
        { type: "triangle", x: tipX, y: tipY, x2: baseX + nx, y2: baseY + ny, x3: baseX - nx, y3: baseY - ny, fill: p.color, opacity },
        { type: "rect", x: bx, y: by, w, h, radius: h * 0.3, fill: p.color, stroke: "#1b1b1f", strokeWidth: 3, opacity },
        { type: "text", font: p.font, x: p.x, y: p.y + p.size * 0.35 * scale, text: p.text, size: p.size * scale, fill: p.textColor, bold: true, opacity },
    ];
}
