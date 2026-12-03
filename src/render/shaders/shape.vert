#version 440
// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
// Plugin shapes, one instance each: a quad around the shape, filled by a signed-distance function.
layout(location = 0) in vec2 corner;   // -1..1
layout(location = 1) in vec4 geom;     // centre.xy, half size.xy (canvas pixels)
layout(location = 2) in vec4 fillIn;   // premultiplied
layout(location = 3) in vec4 strokeIn; // premultiplied
layout(location = 4) in vec4 params;   // kind, corner radius, stroke width, rotation (radians)
layout(location = 5) in vec4 tri01;    // triangle points 0 and 1, relative to the centre
layout(location = 6) in vec4 tri2;     // triangle point 2

layout(location = 0) out vec2 local;
layout(location = 1) flat out vec2 halfSize;
layout(location = 2) flat out vec4 fillColor;
layout(location = 3) flat out vec4 strokeColor;
layout(location = 4) flat out vec4 shapeParams;
layout(location = 5) flat out vec4 triA;
layout(location = 6) flat out vec2 triB;

layout(std140, binding = 0) uniform Canvas {
    mat4 mvp;   // canvas pixels to clip space
    vec4 info;  // x: canvas pixels per output pixel (for the anti-aliasing margin)
} canvas;

void main()
{
    float margin = params.z * 0.5 + 2.0 * canvas.info.x;
    vec2 extent = geom.zw + vec2(margin);
    local = corner * extent;
    float c = cos(params.w), s = sin(params.w);
    vec2 world = geom.xy + vec2(c * local.x - s * local.y, s * local.x + c * local.y);
    halfSize = geom.zw;
    fillColor = fillIn;
    strokeColor = strokeIn;
    shapeParams = params;
    triA = tri01;
    triB = tri2.xy;
    gl_Position = canvas.mvp * vec4(world, 0.0, 1.0);
}
