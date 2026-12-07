#version 440
// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
// Every full-screen filter pass (render/Effects.hpp): one kind per pass, chosen by info.x. Colours are
// premultiplied by alpha, as the compositor draws them. q is a point of the frame, 0..1 from its top left; what
// lies outside the frame (the pasteboard in the editor) passes through untouched.
layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 fragColor;

layout(std140, binding = 0) uniform FilterParams {
    vec4 info;  // kind, time (s), mix, seed
    vec4 size;  // target width, height (pixels), 1/width, 1/height
    vec4 frame; // the frame's part of the target, 0..1: x, y, w, h
    vec4 flags; // y up in NDC, y up in framebuffers, output pixels per canvas pixel, 0
    vec4 p[6];
} u;

layout(binding = 1) uniform sampler2D src; // the previous pass, or the filter's input
layout(binding = 2) uniform sampler2D aux; // the filter's input (for glow, and for mix)

const float PI = 3.14159265;

// Kinds (FilterPass::Kind in Effects.hpp).
const int COPY = 0, GRAY = 1, SEPIA = 2, INVERT = 3, HUE = 4, ADJUST = 5, CURVES = 6, FILL = 7, VIGNETTE = 8,
          CHROMATIC = 9, CHANNELS = 10, SHAKE = 11, WAVE = 12, FUNHOUSE = 13, BLUR1D = 14, RADIALBLUR = 15,
          DIRBLUR = 16, BOKEH = 17, TILTSHIFT = 18, THRESHOLD = 19, ADDGLOW = 20, CRT = 21, VHS = 22, CONSOLE = 23,
          GLITCH = 24, ARTIFACTS = 25, TOON = 26, EDGES = 27, HALFTONE = 28, DISPLACE = 29, FLARE = 30, FILM = 31,
          BEZEL = 32, RAIN = 33, CHROMAKEY = 34, GRAIN = 35;

vec2 texUV(vec2 c) { return u.flags.y > 0.5 ? vec2(c.x, 1.0 - c.y) : c; }
vec2 toUV(vec2 q) { return u.frame.xy + q * u.frame.zw; }
vec2 framePixels() { return u.frame.zw * u.size.xy; }
float unit() { return max(u.flags.z, 1e-4); }
// One output pixel, in frame coordinates.
vec2 onePixel() { return 1.0 / max(framePixels(), vec2(1.0)); }

vec4 S(vec2 q)
{
    vec2 h = 0.5 * onePixel();
    return textureLod(src, texUV(toUV(clamp(q, h, 1.0 - h))), 0.0);
}
vec4 A(vec2 q)
{
    vec2 h = 0.5 * onePixel();
    return textureLod(aux, texUV(toUV(clamp(q, h, 1.0 - h))), 0.0);
}
vec3 straight(vec4 c) { return c.a > 1e-5 ? c.rgb / c.a : vec3(0.0); }
vec4 premul(vec3 rgb, float a) { return vec4(clamp(rgb, 0.0, 1.0) * a, a); }
float luma(vec3 c) { return dot(c, vec3(0.2126, 0.7152, 0.0722)); }

float hash12(vec2 p)
{
    p = fract(p * vec2(0.1031, 0.1030));
    p += dot(p, p.yx + 33.33);
    return fract((p.x + p.y) * p.x);
}
float hash11(float x) { return hash12(vec2(x, x * 1.618 + 0.37)); }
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
    for (int i = 0; i < 4; ++i) {
        v += a * noise(p);
        p = p * 2.03 + vec2(1.7, 9.2);
        a *= 0.5;
    }
    return v;
}

float bayer4(vec2 pix)
{
    const float m[16] = float[16](0.0, 8.0, 2.0, 10.0, 12.0, 4.0, 14.0, 6.0, 3.0, 11.0, 1.0, 9.0, 15.0, 7.0, 13.0, 5.0);
    ivec2 i = ivec2(mod(pix, 4.0));
    return (m[i.y * 4 + i.x] + 0.5) / 16.0;
}

vec3 hueRotate(vec3 c, float degrees)
{
    // In YIQ: the luma stays, the colour turns.
    float a = radians(degrees);
    mat3 toYiq = mat3(0.299, 0.596, 0.211, 0.587, -0.274, -0.523, 0.114, -0.322, 0.312);
    mat3 toRgb = mat3(1.0, 1.0, 1.0, 0.956, -0.272, -1.106, 0.621, -0.647, 1.703);
    vec3 yiq = toYiq * c;
    float ca = cos(a), sa = sin(a);
    yiq.yz = vec2(yiq.y * ca - yiq.z * sa, yiq.y * sa + yiq.z * ca);
    return toRgb * yiq;
}

// Sobel edge strength of the luma round q, `step` output pixels apart.
float edgeAt(vec2 q, float step)
{
    vec2 o = onePixel() * step;
    float tl = luma(straight(S(q + vec2(-o.x, -o.y)))), t = luma(straight(S(q + vec2(0, -o.y)))), tr = luma(straight(S(q + vec2(o.x, -o.y))));
    float l = luma(straight(S(q + vec2(-o.x, 0)))), r = luma(straight(S(q + vec2(o.x, 0))));
    float bl = luma(straight(S(q + vec2(-o.x, o.y)))), b = luma(straight(S(q + vec2(0, o.y)))), br = luma(straight(S(q + vec2(o.x, o.y))));
    float gx = -tl - 2.0 * l - bl + tr + 2.0 * r + br;
    float gy = -tl - 2.0 * t - tr + bl + 2.0 * b + br;
    return length(vec2(gx, gy));
}

// A soft disc average round q, radius r output pixels; `boost` weights bright points (bokeh).
vec4 discBlur(vec2 q, float r, float boost)
{
    if (r < 0.5) return S(q);
    vec2 px = onePixel();
    vec4 sum = vec4(0.0);
    float wsum = 0.0;
    const int N = 48;
    for (int i = 0; i < N; ++i) {
        float k = (float(i) + 0.5) / float(N);
        float a = float(i) * 2.39996; // the golden angle: an even spiral
        vec2 o = vec2(cos(a), sin(a)) * sqrt(k) * r * px;
        vec4 c = S(q + o);
        float w = 1.0 + boost * pow(luma(straight(c)), 4.0) * 8.0;
        sum += c * w;
        wsum += w;
    }
    return sum / wsum;
}

float roundedBox(vec2 p, vec2 halfSize, float r)
{
    vec2 d = abs(p) - halfSize + vec2(r);
    return length(max(d, 0.0)) + min(max(d.x, d.y), 0.0) - r;
}

vec4 run(int kind, vec2 q)
{
    float t = u.info.y;
    vec4 P0 = u.p[0], P1 = u.p[1], P2 = u.p[2];
    vec2 fp = framePixels();
    float aspect = fp.x / max(fp.y, 1.0);
    vec4 c = S(q);
    vec3 rgb = straight(c);
    float a = c.a;

    if (kind == COPY) return c;
    if (kind == GRAY) return premul(mix(rgb, vec3(luma(rgb)), P0.x), a);
    if (kind == SEPIA) {
        vec3 s = vec3(dot(rgb, vec3(0.393, 0.769, 0.189)), dot(rgb, vec3(0.349, 0.686, 0.168)), dot(rgb, vec3(0.272, 0.534, 0.131)));
        return premul(mix(rgb, s, P0.x), a);
    }
    if (kind == INVERT) {
        if (P0.x <= 0.0) return premul(1.0 - rgb, a);
        return premul(mix(rgb, 1.0 - rgb, step(P0.x, rgb)), a); // solarize: only above the threshold
    }
    if (kind == HUE) return premul(hueRotate(rgb, P0.x), a);
    if (kind == ADJUST) {
        rgb = mix(vec3(luma(rgb)), rgb, 1.0 + P0.z);
        rgb = (rgb - 0.5) * (1.0 + P0.y) + 0.5;
        rgb = rgb + P0.x * 0.5;
        rgb = pow(clamp(rgb, 0.0, 1.0), vec3(exp2(-P0.w * 1.5)));
        return premul(rgb, a);
    }
    if (kind == CURVES) {
        float lift = P0.x * 0.25, gain = 1.0 + P0.z * 0.5;
        rgb = gain * (rgb + lift * (1.0 - rgb));
        rgb = pow(clamp(rgb, 0.0, 1.0), vec3(exp2(-P0.y * 1.2)));
        rgb = pow(rgb, exp2(-vec3(P0.w, P1.x, P1.y) * 0.6));
        return premul(rgb, a);
    }
    if (kind == FILL) {
        vec3 f = P0.xyz;
        int mode = int(P1.x + 0.5);
        vec3 b = f;
        if (mode == 1) b = rgb * f;
        else if (mode == 2) b = 1.0 - (1.0 - rgb) * (1.0 - f);
        else if (mode == 3) b = mix(2.0 * rgb * f, 1.0 - 2.0 * (1.0 - rgb) * (1.0 - f), step(0.5, rgb));
        else if (mode == 4) b = f * (luma(rgb) / max(luma(f), 0.05));
        return premul(mix(rgb, b, P0.w), a);
    }
    if (kind == VIGNETTE) {
        // shape, size, softness, darkness; P1.x edge blur
        int shape = int(P0.x + 0.5);
        vec2 d = q - 0.5;
        float dist;
        if (shape == 0) dist = length(d * 2.0);
        else if (shape == 1) dist = length(vec2(d.x * aspect, d.y) * 2.0) / max(aspect, 1.0) * 1.0;
        else dist = max(abs(d.x), abs(d.y)) * 2.0;
        float inner = mix(0.2, 1.1, P0.y);
        float f = smoothstep(inner, inner + mix(0.02, 1.0, P0.z), dist);
        vec3 col = rgb;
        if (P1.x > 0.0) col = straight(discBlur(q, f * P1.x * 24.0 * unit(), 0.0));
        col *= 1.0 - f * P0.w;
        return premul(col, a);
    }
    if (kind == CHROMATIC) {
        vec2 d = q - 0.5;
        vec2 o = mix(normalize(d + 1e-5) * 0.5, d, P0.y) * P0.x * 0.03;
        vec4 r = S(q + o), b = S(q - o);
        return vec4(r.r, c.g, b.b, max(a, max(r.a, b.a)));
    }
    if (kind == CHANNELS) {
        vec2 s = vec2(0.04, 0.04 * aspect);
        vec4 r = S(q - P0.xy * s), g = S(q - P0.zw * s), b = S(q - P1.xy * s);
        return vec4(r.r, g.g, b.b, max(r.a, max(g.a, b.a)));
    }
    if (kind == SHAKE) {
        // P0: dx, dy (frame fractions), angle (radians), zoom
        vec2 d = (q - 0.5) * vec2(aspect, 1.0);
        float ca = cos(P0.z), sa = sin(P0.z);
        d = vec2(d.x * ca - d.y * sa, d.x * sa + d.y * ca) / P0.w;
        return S(d / vec2(aspect, 1.0) + 0.5 + P0.xy);
    }
    if (kind == WAVE) {
        // mode, amplitude, frequency, phase; P1: centre
        float amp = P0.y * 0.03;
        if (int(P0.x + 0.5) == 0) {
            vec2 o = vec2(sin(q.y * P0.z * 2.0 * PI + P0.w), 0.5 * sin(q.x * P0.z * 2.0 * PI * 0.7 + P0.w * 1.3)) * amp;
            return S(q + o);
        }
        vec2 d = (q - P1.xy) * vec2(aspect, 1.0);
        float len = length(d);
        vec2 o = d / max(len, 1e-4) * sin(len * P0.z * 2.0 * PI - P0.w) * amp / vec2(aspect, 1.0);
        return S(q + o);
    }
    if (kind == FUNHOUSE) {
        // mode, amount, centre, radius
        if (int(P0.x + 0.5) == 1) {
            float s = 1.0 + P0.y * 0.35 * sin(q.y * PI * 3.0 + 0.6);
            float y = q.y + P0.y * 0.04 * sin(q.x * PI * 2.0);
            return S(vec2(0.5 + (q.x - 0.5) / s, y));
        }
        vec2 d = (q - P0.zw) * vec2(aspect, 1.0);
        float r = length(d) / max(P1.x, 0.01);
        if (r >= 1.0) return c;
        float k = pow(r, 1.0 + P0.y * 0.9);
        vec2 nd = d * (k / max(r, 1e-4));
        return S(P0.zw + nd / vec2(aspect, 1.0));
    }
    if (kind == BLUR1D) {
        // direction (x, y, output pixels per unit), radius in output pixels
        float radius = P0.z;
        if (radius < 0.5) return c;
        float sigma = radius / 2.0;
        vec2 dir = P0.xy * onePixel();
        vec4 sum = vec4(0.0);
        float wsum = 0.0;
        const int N = 12;
        for (int i = -N; i <= N; ++i) {
            float x = float(i) / float(N) * radius;
            float w = exp(-x * x / (2.0 * sigma * sigma));
            sum += S(q + dir * x) * w;
            wsum += w;
        }
        return sum / wsum;
    }
    if (kind == RADIALBLUR) {
        // mode, amount, centre
        vec4 sum = vec4(0.0);
        const int N = 24;
        vec2 ctr = P0.zw;
        for (int i = 0; i < N; ++i) {
            float k = float(i) / float(N - 1);
            vec2 sq;
            if (int(P0.x + 0.5) == 0) {
                sq = ctr + (q - ctr) * (1.0 - P0.y * 0.25 * k);
            } else {
                float ang = P0.y * 0.25 * (k - 0.5);
                vec2 d = (q - ctr) * vec2(aspect, 1.0);
                d = vec2(d.x * cos(ang) - d.y * sin(ang), d.x * sin(ang) + d.y * cos(ang));
                sq = ctr + d / vec2(aspect, 1.0);
            }
            sum += S(sq);
        }
        return sum / float(N);
    }
    if (kind == DIRBLUR) {
        // offset across the whole streak, output pixels
        vec4 sum = vec4(0.0);
        const int N = 24;
        for (int i = 0; i < N; ++i) sum += S(q + P0.xy * onePixel() * (float(i) / float(N - 1) - 0.5));
        return sum / float(N);
    }
    if (kind == BOKEH) return discBlur(q, P0.x, P0.y);
    if (kind == TILTSHIFT) {
        // focus, band, radius (output px), angle (radians)
        vec2 d = vec2((q.x - 0.5) * aspect, q.y - P0.x);
        float across = abs(-sin(P0.w) * d.x + cos(P0.w) * d.y);
        float r = P0.z * smoothstep(P0.y * 0.5, P0.y * 0.5 + 0.25, across);
        return discBlur(q, r, 0.5);
    }
    if (kind == THRESHOLD) {
        // threshold, warmth
        float l = luma(rgb);
        float k = smoothstep(P0.x, min(P0.x + 0.15, 1.0), l);
        vec3 g = rgb * k;
        g = mix(g, vec3(l * k) * vec3(1.0, 0.45, 0.22) * 1.6, P0.y);
        return vec4(g * a, a * k);
    }
    if (kind == ADDGLOW) {
        vec4 base = A(q);
        return vec4(base.rgb + c.rgb * P0.x * (1.0 - base.rgb * 0.5), max(base.a, min(1.0, c.a * P0.x)));
    }
    if (kind == CRT) {
        // scanlines, curvature, mask, vignette; P1.x flicker
        vec2 d = q * 2.0 - 1.0;
        d += d * (d.yx * d.yx) * P0.y * 0.25;
        vec2 cq = d * 0.5 + 0.5;
        if (cq.x < 0.0 || cq.y < 0.0 || cq.x > 1.0 || cq.y > 1.0) return vec4(0.0, 0.0, 0.0, 1.0);
        vec4 s = S(cq);
        vec3 col = straight(s);
        float lines = fp.y / (3.0 * unit());
        float scan = 0.5 + 0.5 * cos(cq.y * lines * 2.0 * PI);
        col *= 1.0 - P0.x * 0.6 * (1.0 - scan);
        int column = int(mod(gl_FragCoord.x, 3.0));
        vec3 m = vec3(1.0 - P0.z * 0.6);
        m = mix(m, vec3(1.0), vec3(equal(ivec3(column), ivec3(0, 1, 2))));
        col *= m * (1.0 + P0.z * 0.35);
        float v = 16.0 * cq.x * cq.y * (1.0 - cq.x) * (1.0 - cq.y);
        col *= mix(1.0, pow(max(v, 0.0), 0.3), P0.w);
        col *= 1.0 - P1.x * 0.12 * (0.5 + 0.5 * sin(t * 2.0 * PI * 12.0));
        return premul(col, max(s.a, 1.0));
    }
    if (kind == VHS) {
        // wobble, noise, bleed, tracking; P1.x faded colour
        float row = floor(q.y * fp.y / (2.0 * unit()));
        float off = (noise(vec2(t * 3.0, q.y * 6.0)) - 0.5) * P0.x * 0.006;
        off += (hash12(vec2(row, floor(t * 30.0))) - 0.5) * P0.x * 0.0015;
        float band = fract(q.y * 0.9 - t * 0.12);
        float inBand = smoothstep(0.0, 0.02, band) * (1.0 - smoothstep(0.04, 0.09, band));
        off += inBand * P0.w * 0.03 * (hash12(vec2(row, floor(t * 24.0))) - 0.3);
        vec2 sq = vec2(q.x + off, q.y);
        vec3 center = straight(S(sq));
        vec3 smear = vec3(0.0);
        for (int i = 0; i < 6; ++i) smear += straight(S(sq - vec2(float(i) * P0.z * 0.0025, 0.0)));
        smear /= 6.0;
        // Sharp luma, smeared colour.
        vec3 col = smear + (luma(center) - luma(smear));
        col = mix(col, vec3(luma(col)), P1.x * 0.6) * mix(1.0, 0.92, P1.x) + vec3(0.03, 0.0, 0.05) * P1.x;
        float n = hash12(floor(gl_FragCoord.xy / unit()) + floor(t * 30.0) * 17.0);
        col += (n - 0.5) * P0.y * 0.35;
        if (hash12(vec2(row * 0.37, floor(t * 20.0))) > 1.0 - P0.y * 0.015) col += 0.6 * hash12(gl_FragCoord.xy + t);
        col += inBand * P0.w * 0.25 * hash12(gl_FragCoord.xy * 0.5 + t);
        return premul(col, max(a, 1.0));
    }
    if (kind == CONSOLE) {
        // pixel (output px), levels, dither, palette
        vec2 cell = vec2(max(P0.x, 1.0));
        vec2 pix = floor(q * fp / cell);
        vec2 cq = (pix + 0.5) * cell / fp;
        vec4 s = S(cq);
        vec3 col = straight(s);
        float th = (bayer4(pix) - 0.5) * P0.z;
        int pal = int(P0.w + 0.5);
        float levels = max(P0.y, 2.0);
        if (pal == 0) {
            col = floor(col * (levels - 1.0) + 0.5 + th) / (levels - 1.0);
        } else if (pal == 1) {
            float l = clamp(floor(luma(col) * 3.0 + 0.5 + th), 0.0, 3.0);
            vec3 g[4] = vec3[4](vec3(0.06, 0.22, 0.06), vec3(0.19, 0.38, 0.19), vec3(0.55, 0.67, 0.06), vec3(0.61, 0.74, 0.06));
            col = g[int(l)];
        } else if (pal == 2) {
            vec3 k[4] = vec3[4](vec3(0.0), vec3(0.33, 1.0, 1.0), vec3(1.0, 0.33, 1.0), vec3(1.0));
            float best = 1e9;
            vec3 pick = k[0];
            vec3 want = col + th * 0.5;
            for (int i = 0; i < 4; ++i) {
                float dd = distance(want, k[i]);
                if (dd < best) { best = dd; pick = k[i]; }
            }
            col = pick;
        } else {
            col = vec3(step(0.5, luma(col) + th * 0.8));
        }
        return premul(col, s.a);
    }
    if (kind == GLITCH) {
        // amount, block, speed, split
        float tick = floor(t * max(P0.z, 0.01));
        float band = floor(q.y / max(P0.y, 0.005));
        float r = hash12(vec2(band, tick));
        vec2 sq = q;
        if (r < P0.x * 0.5) sq.x += (hash12(vec2(band * 1.3, tick + 7.0)) - 0.5) * 0.25 * P0.x;
        float bx = floor(q.x * 8.0);
        if (hash12(vec2(bx + band * 31.0, tick * 1.7)) < P0.x * 0.08) sq.y += (hash12(vec2(bx, tick)) - 0.5) * 0.1;
        float split = P0.w * 0.02 * P0.x * (r < P0.x ? 2.0 : 0.5);
        vec4 rr = S(sq + vec2(split, 0)), gg = S(sq), bb = S(sq - vec2(split, 0));
        vec3 col = vec3(rr.r / max(rr.a, 1e-5), gg.g / max(gg.a, 1e-5), bb.b / max(bb.a, 1e-5));
        if (hash12(vec2(band * 2.1, tick + 3.0)) < P0.x * 0.04) col = 1.0 - col;
        return premul(col, max(gg.a, max(rr.a, bb.a)));
    }
    if (kind == ARTIFACTS) {
        // amount, block (output px), speed
        vec2 cell = vec2(max(P0.y, 2.0));
        vec2 b = floor(q * fp / cell);
        float tick = floor(t * max(P0.z, 0.01));
        float r = hash12(b + tick * 13.1);
        if (r > P0.x * 0.5) return c;
        float pick = hash12(b * 1.7 + tick);
        vec2 within = fract(q * fp / cell);
        if (pick < 0.4) {
            vec2 from = b + floor(vec2(hash12(b + 3.0) - 0.5, hash12(b + 5.0) - 0.5) * 6.0);
            return S((from + within) * cell / fp);
        }
        if (pick < 0.75) {
            vec4 s = S((b + 0.5) * cell / fp);
            vec3 col = floor(straight(s) * 4.0 + 0.5) / 4.0;
            return premul(col, s.a);
        }
        vec4 s = S((b + vec2(within.x, 0.5)) * cell / fp);
        return vec4(s.g, s.b, s.r, s.a);
    }
    if (kind == TOON) {
        // levels, edges, threshold
        float levels = max(P0.x, 2.0);
        vec3 col = floor(rgb * levels + 0.5) / levels;
        float e = edgeAt(q, max(1.0, unit() * 1.5));
        float line = smoothstep(mix(0.05, 0.6, P0.z), mix(0.1, 0.8, P0.z), e);
        col *= 1.0 - line * P0.y;
        return premul(col, a);
    }
    if (kind == EDGES) {
        // strength, mode, colour (P1.xyz)
        float e = clamp(edgeAt(q, max(1.0, unit())) * P0.x, 0.0, 1.0);
        int mode = int(P0.y + 0.5);
        if (mode == 0) return premul(mix(rgb, P1.xyz, e), a);
        if (mode == 1) return premul(e * mix(rgb * 1.6 + 0.2, P1.xyz + 0.001, step(0.01, luma(P1.xyz))), max(a, 1.0));
        return premul(vec3(1.0 - e * 0.9) * mix(vec3(1.0), vec3(0.95, 0.93, 0.88), 0.6), max(a, 1.0));
    }
    if (kind == HALFTONE) {
        // mode, size (output px), angle (radians), colour
        vec2 pix = q * fp;
        float size = max(P0.y, 2.0);
        if (int(P0.x + 0.5) == 1) {
            vec2 cell = floor(pix / size);
            vec4 s = S((cell + 0.5) * size / fp);
            float th = bayer4(cell);
            vec3 col = straight(s);
            col = P0.w > 0.5 ? step(vec3(th), col) : vec3(step(th, luma(col)));
            return premul(col, s.a);
        }
        float ca = cos(P0.z), sa = sin(P0.z);
        vec2 r = vec2(pix.x * ca - pix.y * sa, pix.x * sa + pix.y * ca);
        vec2 cell = floor(r / size);
        vec2 ctr = (cell + 0.5) * size;
        vec2 back = vec2(ctr.x * ca + ctr.y * sa, -ctr.x * sa + ctr.y * ca);
        vec4 s = S(back / fp);
        vec3 col = straight(s);
        float l = luma(col);
        float radius = size * 0.5 * sqrt(1.0 - l) * 1.3;
        float dist = length(r - ctr);
        float dotv = 1.0 - smoothstep(radius - 1.0, radius + 1.0, dist);
        if (P0.w > 0.5) {
            float rad2 = size * 0.5 * sqrt(max(max(col.r, col.g), col.b)) * 1.3;
            float d2 = 1.0 - smoothstep(rad2 - 1.0, rad2 + 1.0, dist);
            return premul(col / max(max(max(col.r, col.g), col.b), 0.05) * d2, max(s.a, 1.0));
        }
        return premul(vec3(1.0 - dotv), max(s.a, 1.0));
    }
    if (kind == DISPLACE) {
        // amount, scale, time offset
        vec2 p = q * vec2(aspect, 1.0) * P0.y + P0.z;
        vec2 o = vec2(fbm(p) - 0.5, fbm(p + vec2(5.2, 1.3)) - 0.5) * P0.x * 0.08;
        return S(q + o);
    }
    if (kind == FLARE) {
        // mode, x, y, strength; P1: colour, P2.x: time offset
        vec3 light = P1.xyz;
        vec3 add = vec3(0.0);
        if (int(P0.x + 0.5) == 0) {
            vec2 asp = vec2(aspect, 1.0);
            vec2 L = P0.yz;
            float d = length((q - L) * asp);
            add += light * (0.02 / (d + 0.02)) * 0.6;                       // the source's glow
            add += light * pow(max(0.0, 1.0 - abs((q.y - L.y) * 30.0)), 2.0) * 0.15 * smoothstep(0.8, 0.0, abs(q.x - L.x)); // a streak
            vec2 axis = vec2(0.5) - L;
            for (int i = 0; i < 6; ++i) {
                float k = 0.35 + float(i) * 0.33;
                vec2 g = L + axis * 2.0 * k * 0.75;
                float rad = 0.015 + 0.03 * hash11(float(i) + 1.0);
                float gd = length((q - g) * asp);
                vec3 tint = mix(light, vec3(0.4, 0.7, 1.0), hash11(float(i) * 2.3));
                add += tint * (1.0 - smoothstep(rad * 0.7, rad, gd)) * 0.12;
            }
            float ringD = length((q - (L + axis * 1.4)) * asp);
            add += light * (1.0 - smoothstep(0.0, 0.01, abs(ringD - 0.12))) * 0.06;
        } else {
            float tt = P2.x;
            float n1 = fbm(vec2(q.x * 1.5 + tt * 0.6, q.y * 0.8 - tt * 0.2));
            float n2 = fbm(vec2(q.x * 0.7 - tt * 0.3 + 4.0, q.y * 1.2 + tt * 0.1));
            float edge = smoothstep(0.35, 0.0, min(q.x, 1.0 - q.x)) * 0.6 + 0.4;
            add += light * pow(n1, 3.0) * 2.2 * edge;
            add += mix(light, vec3(1.0, 0.25, 0.35), 0.6) * pow(n2, 4.0) * 2.0 * edge;
        }
        vec3 col = 1.0 - (1.0 - rgb) * (1.0 - clamp(add * P0.w, 0.0, 1.0)); // screen
        return premul(col, max(a, min(1.0, luma(add * P0.w))));
    }
    if (kind == FILM) {
        // grain, scratches, jitter, flicker; P1.x sprockets
        float tick = floor(t * 24.0);
        vec2 sq = q + vec2(0.0, (hash11(tick) - 0.5) * 0.012 * P0.z);
        vec4 s = S(sq);
        vec3 col = straight(s);
        col *= 1.0 + (hash11(tick * 1.3) - 0.5) * 0.25 * P0.w;
        float n = hash12(floor(gl_FragCoord.xy / max(unit() * 1.2, 1.0)) + tick * 7.3) - 0.5;
        col += n * P0.x * 0.3 * (1.0 - abs(luma(col) - 0.5));
        for (int i = 0; i < 3; ++i) {
            float on = step(hash11(tick + float(i) * 11.0), P0.y * 0.7);
            float x = hash11(tick * 0.7 + float(i) * 3.1);
            float w = 0.0008 + 0.0012 * hash11(float(i) + tick);
            col += on * 0.35 * (1.0 - smoothstep(0.0, w, abs(q.x - x - 0.01 * sin(q.y * 9.0 + tick))));
        }
        if (P1.x > 0.0) {
            float edgeW = 0.07 * P1.x / aspect;
            float side = min(q.x, 1.0 - q.x);
            if (side < edgeW) {
                float hy = fract(sq.y * 9.0);
                float hx = side / edgeW;
                float hole = roundedBox(vec2((hx - 0.5) * edgeW * aspect * 9.0, hy - 0.5), vec2(0.22, 0.28), 0.08);
                col = hole < 0.0 ? vec3(0.92, 0.88, 0.8) : vec3(0.03, 0.025, 0.02);
                return premul(col, 1.0);
            }
        }
        return premul(col, max(s.a, 1.0));
    }
    if (kind == BEZEL) {
        // style, thickness, colour (P1.xyz)
        int style = int(P0.x + 0.5);
        vec2 p = (q - 0.5) * vec2(aspect, 1.0);
        vec2 hs = vec2(aspect, 1.0) * 0.5;
        float th = P0.y;
        float radius, width;
        if (style == 0) { width = 0.02 + th * 0.08; radius = 0.015; }
        else if (style == 1) { width = 0.04 + th * 0.12; radius = 0.08; }
        else if (style == 2) { width = 0.015 + th * 0.05; radius = 0.09; }
        else { width = 0.0; radius = 0.02 + th * 0.12; }
        float inner = roundedBox(p, hs - vec2(width), radius);
        float px = 1.0 / fp.y;
        float inside = 1.0 - smoothstep(-px, px, inner);
        vec3 frameCol = P1.xyz;
        // A little light on the frame's inner edge, as on a real bezel.
        float rim = 1.0 - smoothstep(0.0, 0.006, abs(inner + 0.002));
        vec3 fc = frameCol * (0.85 + 0.3 * (0.5 - q.y)) + rim * 0.08;
        if (style == 2) {
            float notch = roundedBox(p - vec2(0.0, -hs.y + width + 0.018), vec2(0.07, 0.016), 0.016);
            inside *= smoothstep(-px, px, notch);
        }
        if (style == 1) {
            // Glass: a soft reflection across the top.
            vec3 col = rgb + vec3(0.06) * smoothstep(0.3, -0.5, p.y + p.x * 0.3) * inside;
            return vec4(mix(fc, clamp(col, 0.0, 1.0) * a, inside), mix(1.0, a, inside));
        }
        if (style == 3) return c * inside;
        return vec4(mix(fc, rgb * a, inside), mix(1.0, a, inside));
    }
    if (kind == RAIN) {
        // amount, size, slide speed, misted glass
        vec2 pq = q * vec2(aspect, 1.0);
        vec2 offset = vec2(0.0);
        float drop = 0.0;
        for (int lyr = 0; lyr < 2; ++lyr) {
            float scale = mix(9.0, 4.0, P0.y) * (lyr == 0 ? 1.0 : 1.9);
            vec2 g = pq * scale;
            g.y += t * P0.z * (lyr == 0 ? 0.25 : 0.15) * scale * 0.3;
            vec2 id = floor(g);
            vec2 f = fract(g) - 0.5;
            float h = hash12(id + float(lyr) * 37.0);
            if (h > P0.x) continue;
            vec2 ctr = vec2(hash12(id * 1.3) - 0.5, hash12(id * 2.1) - 0.5) * 0.6;
            ctr.y += sin(t * (1.0 + h * 3.0) + h * 20.0) * 0.08 * P0.z;
            float rad = mix(0.12, 0.3, hash12(id * 3.7));
            vec2 d = f - ctr;
            d.y *= 0.8 + 0.4 * step(0.0, d.y); // a little heavier at the bottom
            float inside = 1.0 - smoothstep(rad * 0.85, rad, length(d));
            offset += -d / rad * inside * 0.04 / scale * 4.0;
            drop = max(drop, inside);
        }
        vec2 sq = q + offset / vec2(aspect, 1.0);
        vec4 sharp = S(sq);
        vec4 misty = discBlur(q, P0.w * 10.0 * unit(), 0.0);
        vec4 col = mix(misty, sharp, max(drop, 1.0 - P0.w));
        return col;
    }
    if (kind == CHROMAKEY) {
        // key Cb, Cr, tolerance, softness; P1.x spill
        vec2 chroma = vec2(dot(rgb, vec3(-0.1146, -0.3854, 0.5)), dot(rgb, vec3(0.5, -0.4542, -0.0458)));
        float strength = length(chroma);
        float d = distance(chroma / max(strength, 1e-5), normalize(P0.xy + 1e-5));
        float keep = smoothstep(P0.z, P0.z + max(P0.w, 1e-4), d);
        keep = max(keep, 1.0 - smoothstep(0.03, 0.08, strength));
        vec3 col = mix(mix(vec3(luma(rgb)), rgb, 0.3), rgb, mix(1.0 - P1.x, 1.0, keep));
        return premul(col, a * keep);
    }
    if (kind == GRAIN) {
        // amount, size (output px), colour
        vec2 cell = floor(gl_FragCoord.xy / max(P0.y, 1.0));
        float tick = floor(t * 24.0);
        vec3 n = vec3(hash12(cell + tick * 7.1), hash12(cell * 1.3 + tick * 3.7), hash12(cell * 0.7 + tick * 5.3)) - 0.5;
        n = mix(vec3(n.x), n, P0.z);
        return premul(rgb + n * P0.x * 0.35 * (1.1 - abs(luma(rgb) - 0.5)), a);
    }
    return c;
}

void main()
{
    // What lies off the frame passes through.
    vec2 q = (uv - u.frame.xy) / max(u.frame.zw, vec2(1e-6));
    vec4 here = textureLod(src, texUV(uv), 0.0);
    if (q.x < 0.0 || q.y < 0.0 || q.x > 1.0 || q.y > 1.0) {
        fragColor = int(u.info.x + 0.5) == ADDGLOW ? textureLod(aux, texUV(uv), 0.0) : (u.info.z < 1.0 ? textureLod(aux, texUV(uv), 0.0) : here);
        return;
    }
    vec4 result = run(int(u.info.x + 0.5), q);
    // The filter's strength: its input where mix is 0.
    fragColor = u.info.z < 1.0 ? mix(A(q), result, u.info.z) : result;
}
