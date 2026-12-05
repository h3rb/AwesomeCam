// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
// Arrow: grows from its tail to its tip over 0.3 s, then stays.

function render(time, p) {
    const t = Math.min(1, Math.max(0, time / 0.3));
    if (t <= 0) return [];
    const e = 1 - Math.pow(1 - t, 3);
    const dx = p.targetX - p.x, dy = p.targetY - p.y;
    const len = Math.hypot(dx, dy) || 1;
    const ux = dx / len, uy = dy / len;
    const tipX = p.x + dx * e, tipY = p.y + dy * e;
    const head = Math.max(16, p.width * 3);
    const baseX = tipX - ux * head, baseY = tipY - uy * head;
    const nx = -uy * head * 0.6, ny = ux * head * 0.6;
    const out = [];
    if (len * e > head) out.push({ type: "line", x: p.x, y: p.y, x2: baseX + ux * 2, y2: baseY + uy * 2, width: p.width, stroke: p.color });
    out.push({ type: "triangle", x: tipX, y: tipY, x2: baseX + nx, y2: baseY + ny, x3: baseX - nx, y3: baseY - ny, fill: p.color });
    return out;
}
