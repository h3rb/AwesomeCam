#version 440
// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
// A triangle that covers the whole target, for a filter pass. uv is the picture's own coordinates: 0,0 at
// the top left whatever the graphics API.
layout(location = 0) out vec2 uv;

layout(std140, binding = 0) uniform FilterParams {
    vec4 info;  // kind, time (s), mix, seed
    vec4 size;  // target width, height (pixels), 1/width, 1/height
    vec4 frame; // the frame's part of the target, 0..1: x, y, w, h
    vec4 flags; // y up in NDC, y up in framebuffers, output pixels per canvas pixel, 0
    vec4 p[6];
} u;

void main()
{
    const vec2 corner = vec2((gl_VertexIndex << 1) & 2, gl_VertexIndex & 2); // (0,0) (2,0) (0,2)
    uv = corner;
    gl_Position = vec4(corner.x * 2.0 - 1.0, u.flags.x > 0.5 ? 1.0 - corner.y * 2.0 : corner.y * 2.0 - 1.0, 0.0, 1.0);
}
