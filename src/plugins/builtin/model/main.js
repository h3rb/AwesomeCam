// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
// 3D model: the host draws the file, lit. This turns it, moves it from where it starts to where it ends,
// and fades it in.

function travel(move, t) {
    if (move === "none") return 0;
    if (move === "bounce") {
        const k = 7.5625;
        let x = t;
        if (x < 1 / 2.75) return k * x * x;
        if (x < 2 / 2.75) { x -= 1.5 / 2.75; return k * x * x + 0.75; }
        if (x < 2.5 / 2.75) { x -= 2.25 / 2.75; return k * x * x + 0.9375; }
        x -= 2.625 / 2.75;
        return k * x * x + 0.984375;
    }
    return t * t * (3 - 2 * t); // ease (and arc)
}

function render(time, p) {
    const duration = p.clipDuration;
    if (!p.model) return [];
    const opacity = Math.min(1, Math.max(0, time / 0.3));
    if (opacity <= 0) return [];
    const length = duration > 0 ? duration : 5;
    const t = Math.min(1, Math.max(0, time / length));
    const k = travel(String(p.move), t);
    const ex = p.endX >= 0 ? p.endX : p.x, ey = p.endY >= 0 ? p.endY : p.y, es = p.endSize > 0 ? p.endSize : p.size;
    let x = p.x + (ex - p.x) * k, y = p.y + (ey - p.y) * k;
    if (p.move === "arc") y -= Math.sin(t * Math.PI) * Math.min(360, Math.abs(ex - p.x) * 0.35 + 120);
    const size = p.size + (es - p.size) * k;
    const tilt = p.tilt + p.wobble * Math.sin(time * 2.1);
    return [{ type: "model", model: p.model, x, y, size, rotation: p.turn + p.spin * time, tilt, fill: p.color, opacity }];
}
