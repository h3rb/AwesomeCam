#version 440
// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
// One layer: a unit quad placed by the layer's matrix.
layout(location = 0) in vec2 position; // 0..1, top-left origin
layout(location = 0) out vec2 uv;

layout(std140, binding = 0) uniform Layer {
    mat4 mvp;
    vec4 params; // x opacity, y 1 = NV12 (else three planes), z 1 = full range, w 1 = BT.601 (else BT.709)
    vec4 shape;  // x corner radius, y width, z height (output pixels), w pixel block size
    vec4 mask;   // the part drawn, in 0..1 layer coordinates (z 0: all)
    vec4 source; // the part of the frame shown, in 0..1 frame coordinates (a crop)
    vec4 border; // rgb, a width in output pixels (0: none)
    vec4 key;    // a colour taken out: Cb, Cr, tolerance, softness (tolerance 0: none)
    vec4 adjust; // colour adjustment: brightness shift, contrast, saturation, 1 when on
    vec4 wipe;   // a wipe: x pattern (0: none), y progress, z softness
} layer;

void main()
{
    uv = position;
    gl_Position = layer.mvp * vec4(position, 0.0, 1.0);
}
