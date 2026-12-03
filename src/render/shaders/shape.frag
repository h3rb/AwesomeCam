#version 440
// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
// Signed distances (negative inside) for the plugin shape kinds, anti-aliased over one output pixel.
layout(location = 0) in vec2 local;
layout(location = 1) flat in vec2 halfSize;
layout(location = 2) flat in vec4 fillColor;
layout(location = 3) flat in vec4 strokeColor;
layout(location = 4) flat in vec4 shapeParams;
layout(location = 5) flat in vec4 triA;
layout(location = 6) flat in vec2 triB;
layout(location = 0) out vec4 fragColor;

layout(std140, binding = 0) uniform Canvas {
    mat4 mvp;
    vec4 info;
} canvas;

float roundBox(vec2 p, vec2 b, float r)
{
    r = min(r, min(b.x, b.y));
    vec2 q = abs(p) - b + vec2(r);
    return length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - r;
}

float ellipse(vec2 p, vec2 r)
{
    // Distance estimate: exact on circles, close enough for anti-aliasing elsewhere.
    float k0 = length(p / r);
    float k1 = length(p / (r * r));
    return k0 < 1e-4 ? -min(r.x, r.y) : k0 * (k0 - 1.0) / k1;
}

float capsule(vec2 p, vec2 b)
{
    // Segment along x with round caps; b.y is the radius.
    vec2 q = vec2(max(abs(p.x) - (b.x - b.y), 0.0), p.y);
    return length(q) - b.y;
}

float triangle(vec2 p, vec2 p0, vec2 p1, vec2 p2)
{
    vec2 e0 = p1 - p0, e1 = p2 - p1, e2 = p0 - p2;
    vec2 v0 = p - p0, v1 = p - p1, v2 = p - p2;
    vec2 pq0 = v0 - e0 * clamp(dot(v0, e0) / dot(e0, e0), 0.0, 1.0);
    vec2 pq1 = v1 - e1 * clamp(dot(v1, e1) / dot(e1, e1), 0.0, 1.0);
    vec2 pq2 = v2 - e2 * clamp(dot(v2, e2) / dot(e2, e2), 0.0, 1.0);
    float s = sign(e0.x * e2.y - e0.y * e2.x);
    vec2 d = min(min(vec2(dot(pq0, pq0), s * (v0.x * e0.y - v0.y * e0.x)),
                     vec2(dot(pq1, pq1), s * (v1.x * e1.y - v1.y * e1.x))),
                     vec2(dot(pq2, pq2), s * (v2.x * e2.y - v2.y * e2.x)));
    return -sqrt(d.x) * sign(d.y);
}

void main()
{
    int kind = int(shapeParams.x + 0.5);
    float d;
    if (kind == 0) d = roundBox(local, halfSize, shapeParams.y);
    else if (kind == 1) d = ellipse(local, max(halfSize, vec2(0.5)));
    else if (kind == 2) d = capsule(local, halfSize);
    else d = triangle(local, triA.xy, triA.zw, triB);

    float aa = max(fwidth(d), 1e-4);
    float fillCover = clamp(0.5 - d / aa, 0.0, 1.0);
    float sw = shapeParams.z;
    float strokeCover = sw > 0.0 ? clamp(0.5 - (abs(d) - sw * 0.5) / aa, 0.0, 1.0) : 0.0;
    vec4 f = fillColor * fillCover;
    vec4 s = strokeColor * strokeCover;
    fragColor = s + f * (1.0 - s.a);
}
