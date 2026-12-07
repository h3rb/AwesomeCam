#version 440
// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
// Particle effects (render/Effects.hpp): drawn over the picture from the time alone, so any frame can be drawn
// without the ones before it (scrubbing and export agree). Particles live in up to three depth layers: far ones
// small, sharp and slow; near ones big, soft and fast. Each layer is a grid moving with the layer's velocity,
// one particle at most per cell, wandering inside it. They are blended over the picture (normal, screen or add)
// and keep their own transparency where the picture has none, so they work over a single layer too.
layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 fragColor;

layout(std140, binding = 0) uniform FilterParams {
    vec4 info;  // kind, time (s), mix, seed
    vec4 size;  // target width, height (pixels), 1/width, 1/height
    vec4 frame; // the frame's part of the target, 0..1: x, y, w, h
    vec4 flags; // y up in NDC, y up in framebuffers, output pixels per canvas pixel, 0
    vec4 p[6];
} u;

layout(binding = 1) uniform sampler2D src;
layout(binding = 2) uniform sampler2D aux;

const float PI = 3.14159265;

// Kinds (Effects.cpp): 100 and up.
const int DOTS = 100, SMOKE = 101, FOG = 102, DATA = 103, BLOCKS = 104;
// DOTS shapes.
const int SOFT = 0, DISC = 1, STREAK = 2, FLAKE = 3, SPARK = 4, RING = 5, CONFETTI = 6, FIREFLY = 7, STAR = 8;

vec2 texUV(vec2 c) { return u.flags.y > 0.5 ? vec2(c.x, 1.0 - c.y) : c; }
vec2 toUV(vec2 q) { return u.frame.xy + q * u.frame.zw; }
vec2 framePixels() { return u.frame.zw * u.size.xy; }

float hash12(vec2 p)
{
    p = fract(p * vec2(0.1031, 0.1030));
    p += dot(p, p.yx + 33.33);
    return fract((p.x + p.y) * p.x);
}
vec2 hash22(vec2 p) { return vec2(hash12(p), hash12(p + vec2(17.3, 5.1))); }
float noise(vec2 p)
{
    vec2 i = floor(p);
    vec2 f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    return mix(mix(hash12(i), hash12(i + vec2(1, 0)), f.x), mix(hash12(i + vec2(0, 1)), hash12(i + vec2(1, 1)), f.x), f.y);
}
float fbm(vec2 p)
{
    float v = 0.0, a = 0.5;
    for (int i = 0; i < 5; ++i) {
        v += a * noise(p);
        p = p * 2.02 + vec2(3.1, 7.7);
        a *= 0.5;
    }
    return v;
}

// Particles: P0 amount, size (frame heights), speed (frame heights a second), direction (radians, 0 right, PI/2
// down); P1 wander, depth (0 flat .. 1 deep), shape, layers; P2 colour, opacity; P3 colour variation, twinkle,
// spin, seed. Returns premultiplied colour.
vec4 dots(vec2 q, float aspect, float t)
{
    vec4 P0 = u.p[0], P1 = u.p[1], P2 = u.p[2], P3 = u.p[3];
    float px2h = u.flags.z / max(framePixels().y, 1.0); // canvas pixels to frame heights
    P0.yz *= px2h;
    int shape = int(P1.z + 0.5);
    int layers = int(clamp(P1.w, 1.0, 3.0) + 0.5);
    vec2 dir = vec2(cos(P0.w), sin(P0.w));
    vec2 pos = vec2(q.x * aspect, q.y); // frame heights
    vec4 acc = vec4(0.0);
    for (int l = 0; l < 3; ++l) {
        if (l >= layers) break;
        // 0 is the farthest.
        float near = layers == 1 ? 0.5 : float(l) / float(layers - 1);
        float scale = mix(1.0, mix(1.0, 3.2, P1.y), near);    // nearer: bigger
        float speed = P0.z * mix(1.0, mix(1.0, 2.2, P1.y), near);
        float blur = mix(0.0, P1.y, near * near);              // nearer: softer
        float radius = P0.y * scale * 0.5;
        // Streaks need room along their length; everything else room round itself.
        float extent = radius;
        if (shape == STREAK) extent = max(radius, radius * mix(6.0, 14.0, near) * clamp(speed * 2.0, 0.3, 2.0) * 0.35);
        if (shape == SPARK) extent = radius * 2.0;
        float cell = max(extent * 2.0 * mix(6.0, 1.8, P0.x), 0.004);
        vec2 drift = dir * speed * t;
        vec2 g = (pos - drift) / cell + vec2(float(l) * 13.7, float(l) * 7.1) + P3.w;
        vec2 id0 = floor(g);
        for (int dy = -1; dy <= 1; ++dy) {
            for (int dx = -1; dx <= 1; ++dx) {
                vec2 id = id0 + vec2(dx, dy);
                vec2 h = hash22(id * 1.37 + float(l));
                if (hash12(id + float(l) * 3.3) > mix(0.35, 1.0, P0.x)) continue;
                float phase = h.x * 6.2831;
                vec2 wob = vec2(sin(t * (0.6 + h.y) + phase), cos(t * (0.5 + h.x * 0.7) + phase * 1.3)) * P1.x * 0.35;
                vec2 ctr = id + 0.5 + (h - 0.5) * 0.8 + wob;
                vec2 d = (g - ctr) * cell; // frame heights
                float rr = radius * mix(0.55, 1.0, hash12(id + 9.1));
                float a = 0.0;
                vec3 col = P2.rgb;
                // A little variety in colour.
                col = mix(col, col * vec3(0.8 + 0.4 * h.x, 0.8 + 0.4 * h.y, 0.8 + 0.4 * hash12(id + 5.0)), P3.x);
                float soft = mix(0.15, 1.0, blur);
                if (shape == SOFT) {
                    float r = length(d) / rr;
                    a = exp(-r * r * mix(2.5, 1.4, blur));
                } else if (shape == DISC) {
                    float r = length(d) / rr;
                    float edge = 1.0 - smoothstep(1.0 - soft * 0.6, 1.0, r);
                    a = edge * (0.55 + 0.45 * smoothstep(0.5, 0.95, r)); // a brighter rim, as real bokeh has
                } else if (shape == STREAK) {
                    vec2 along = vec2(dot(d, dir), dot(d, vec2(-dir.y, dir.x)));
                    float len = rr * mix(6.0, 14.0, near) * clamp(speed * 2.0, 0.3, 2.0);
                    float w = max(rr * 0.3, 0.7 / max(framePixels().y, 1.0)); // at least most of an output pixel
                    a = 1.6 * (1.0 - smoothstep(0.0, len, abs(along.x))) * exp(-(along.y * along.y) / (w * w)) * mix(0.6, 1.0, h.y);
                } else if (shape == FLAKE) {
                    float r = length(d) / rr;
                    a = exp(-r * r * mix(5.0, 2.0, blur));
                    float ang = atan(d.y, d.x) + t * P3.z * (h.x - 0.5) * 4.0;
                    a += (1.0 - blur) * 0.35 * exp(-r * 3.0) * pow(abs(cos(ang * 3.0)), 12.0);
                } else if (shape == SPARK) {
                    vec2 along = vec2(dot(d, dir), dot(d, vec2(-dir.y, dir.x)));
                    float len = rr * 4.0;
                    a = exp(-pow(along.x / len, 2.0) * 2.0 - pow(along.y / (rr * 0.35), 2.0));
                    float life = fract(t * (0.5 + h.y) + h.x);
                    a *= smoothstep(1.0, 0.6, life) * smoothstep(0.0, 0.05, life);
                    col = mix(vec3(1.0, 0.95, 0.7), col, smoothstep(0.0, 0.6, life));
                } else if (shape == RING) {
                    float r = length(d) / rr;
                    a = smoothstep(0.7, 0.92, r) * (1.0 - smoothstep(0.95, 1.0, r)) + 0.5 * exp(-pow((length(d - vec2(-0.35, -0.35) * rr)) / (rr * 0.18), 2.0));
                } else if (shape == CONFETTI) {
                    float ang = t * P3.z * (2.0 + h.x * 5.0) + phase;
                    vec2 rd = vec2(cos(ang) * d.x - sin(ang) * d.y, sin(ang) * d.x + cos(ang) * d.y);
                    float flip = abs(cos(t * (2.0 + h.y * 3.0) + phase));
                    vec2 box = vec2(rr, rr * 0.5 * max(flip, 0.15));
                    vec2 e = abs(rd) - box;
                    a = 1.0 - smoothstep(-rr * 0.05, rr * 0.05 + blur * rr * 0.5, max(e.x, e.y));
                    float pick = hash12(id + 21.0);
                    col = pick < 0.2 ? vec3(1.0, 0.25, 0.35) : pick < 0.4 ? vec3(1.0, 0.8, 0.2) : pick < 0.6 ? vec3(0.25, 0.7, 1.0)
                        : pick < 0.8 ? vec3(0.4, 0.95, 0.5) : vec3(0.85, 0.45, 1.0);
                    col = mix(col, P2.rgb, 1.0 - P3.x);
                    col *= 0.7 + 0.3 * flip;
                } else if (shape == FIREFLY) {
                    float r = length(d) / rr;
                    float blink = smoothstep(0.3, 1.0, sin(t * (1.0 + h.y * 2.0) + phase * 3.0) * 0.5 + 0.5);
                    a = (exp(-r * r * 6.0) + 0.35 * exp(-r * 1.8)) * blink;
                } else {
                    float r = length(d) / rr;
                    float tw = mix(1.0, 0.5 + 0.5 * sin(t * (2.0 + h.y * 5.0) + phase), P3.y);
                    a = (exp(-r * r * 5.0) + 0.35 * exp(-abs(d.x) / (rr * 0.08)) * exp(-abs(d.y) / (rr * 1.2))
                         + 0.25 * exp(-abs(d.y) / (rr * 0.08)) * exp(-abs(d.x) / (rr * 1.2))) * tw;
                }
                if (shape != FIREFLY && shape != STAR) a *= mix(1.0, 0.5 + 0.5 * sin(t * 3.0 * (1.0 + h.y) + phase), P3.y);
                a = clamp(a * P2.w * mix(0.75, 1.0, near), 0.0, 1.0);
                acc.rgb = acc.rgb * (1.0 - a) + col * a;
                acc.a = acc.a + a * (1.0 - acc.a);
            }
        }
    }
    return acc;
}

// Smoke or ash plumes: P0 amount, scale, speed, rise (direction, radians); P1 height (where it gathers: 0 bottom ..
// 1 all over), detail; P2 colour, opacity.
vec4 smoke(vec2 q, float aspect, float t, bool fog)
{
    vec4 P0 = u.p[0], P1 = u.p[1], P2 = u.p[2];
    vec2 p = vec2(q.x * aspect, q.y) * P0.y;
    vec2 dir = vec2(cos(P0.w), sin(P0.w));
    float tt = t * P0.z;
    vec2 warp = vec2(fbm(p + vec2(0.0, tt * 0.5)), fbm(p + vec2(5.2, 1.3) - tt * 0.3));
    float n = fbm(p * 1.3 + warp * mix(1.5, 3.0, P1.y) - dir * tt);
    float n2 = fbm(p * 2.7 - warp - dir * tt * 1.7 + 11.0);
    float d = fog ? mix(n, n2, 0.35) : n * 0.7 + n2 * 0.5;
    // Where it gathers: fog lies low, smoke climbs from the bottom.
    float ground = mix(smoothstep(0.0, 1.0, q.y) * 1.4, 1.0, P1.x);
    float a = smoothstep(1.0 - P0.x * 0.8, 1.15 - P0.x * 0.6, d) * ground;
    if (fog) a = clamp((d - 0.25) * 1.6 * P0.x * 1.4, 0.0, 1.0) * ground;
    a = clamp(a * P2.w, 0.0, 1.0);
    vec3 col = P2.rgb * mix(0.8, 1.1, n2);
    return vec4(col * a, a);
}

// Streams of falling characters: P0 amount (columns lit), size (glyph height, frame heights), speed, trail length;
// P2 colour, opacity; P1.x head brightness.
vec4 dataStreams(vec2 q, float aspect, float t)
{
    vec4 P0 = u.p[0], P1 = u.p[1], P2 = u.p[2];
    float px2h = u.flags.z / max(framePixels().y, 1.0);
    P0.yz *= px2h;
    float gh = max(P0.y, 0.006);
    vec2 pos = vec2(q.x * aspect, q.y) / vec2(gh * 0.62, gh);
    float column = floor(pos.x);
    if (hash12(vec2(column, 3.7)) > P0.x) return vec4(0.0);
    float speed = P0.z * (0.5 + hash12(vec2(column, 1.1))) / gh;
    float y = pos.y - t * speed - hash12(vec2(column, 8.3)) * 100.0;
    float row = floor(y);
    float len = mix(4.0, 30.0, P0.w);
    float k = fract(-row / len + hash12(vec2(column, 4.4)));
    float trail = pow(k, 2.5);
    // A glyph: a 3 x 5 pattern of blocks that changes now and then.
    vec2 cellPos = fract(vec2(pos.x, y));
    vec2 b = floor(cellPos * vec2(3.0, 5.0) * 0.999);
    float glyph = hash12(vec2(column, row) + floor(t * (2.0 + 6.0 * hash12(vec2(row, column)))) * 0.37);
    float bit = step(0.45, hash12(b + glyph * 91.0));
    vec2 inBlock = fract(cellPos * vec2(3.0, 5.0));
    bit *= step(0.12, inBlock.x) * step(0.12, inBlock.y) * step(cellPos.x, 0.85) * step(cellPos.y, 0.9);
    float head = step(0.97, k);
    vec3 col = mix(P2.rgb, vec3(0.9, 1.0, 0.95), head * P1.x);
    float a = clamp(bit * trail * P2.w, 0.0, 1.0);
    return vec4(col * a, a);
}

// Glitch blocks: rectangles of colour and scan lines flashing on and off. P0 amount, size, speed; P2 colour,
// opacity; P1.x colour variation.
vec4 blocks(vec2 q, float aspect, float t)
{
    vec4 P0 = u.p[0], P1 = u.p[1], P2 = u.p[2];
    P0.y *= u.flags.z / max(framePixels().y, 1.0);
    float tick = floor(t * max(P0.z, 0.1));
    vec4 acc = vec4(0.0);
    for (int i = 0; i < 3; ++i) {
        float s = P0.y * (1.0 + float(i));
        vec2 grid = vec2(q.x * aspect, q.y) / vec2(s * 2.5, s * 0.35);
        vec2 id = floor(grid);
        float h = hash12(id + tick * 7.13 + float(i) * 31.0);
        if (h > P0.x * 0.06) continue;
        float pick = hash12(id * 1.9 + tick);
        vec3 col = mix(P2.rgb, pick < 0.33 ? vec3(1.0, 0.1, 0.4) : pick < 0.66 ? vec3(0.1, 0.9, 1.0) : vec3(1.0), P1.x);
        float scan = 0.7 + 0.3 * step(0.5, fract(q.y * framePixels().y / 3.0));
        float a = P2.w * scan * (0.4 + 0.6 * hash12(id + 2.0));
        acc.rgb = acc.rgb * (1.0 - a) + col * a;
        acc.a = acc.a + a * (1.0 - acc.a);
    }
    return acc;
}

void main()
{
    vec4 here = textureLod(src, texUV(uv), 0.0);
    vec2 q = (uv - u.frame.xy) / max(u.frame.zw, vec2(1e-6));
    if (q.x < 0.0 || q.y < 0.0 || q.x > 1.0 || q.y > 1.0) {
        fragColor = here;
        return;
    }
    vec2 fp = framePixels();
    float aspect = fp.x / max(fp.y, 1.0);
    float t = u.info.y;
    int kind = int(u.info.x + 0.5);
    vec4 part;
    if (kind == SMOKE) part = smoke(q, aspect, t, false);
    else if (kind == FOG) part = smoke(q, aspect, t, true);
    else if (kind == DATA) part = dataStreams(q, aspect, t);
    else if (kind == BLOCKS) part = blocks(q, aspect, t);
    else part = dots(q, aspect, t);
    part *= u.info.z; // strength
    // Blend: P4.x 0 normal, 1 screen, 2 add.
    int blend = int(u.p[4].x + 0.5);
    vec3 base = here.rgb;
    vec3 rgb;
    if (blend == 1) rgb = base + part.rgb - base * part.rgb;      // screen (premultiplied)
    else if (blend == 2) rgb = base + part.rgb;                   // add
    else rgb = base * (1.0 - part.a) + part.rgb;                  // over
    float a = here.a + part.a * (1.0 - here.a);
    if (blend != 0) a = max(here.a, max(max(part.r, part.g), part.b) * (1.0 - here.a) + here.a);
    fragColor = vec4(min(rgb, vec3(a)), a);
}
