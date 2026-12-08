#version 440
// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
// YUV 4:2:0 (NV12, three planes, or three and alpha) to RGB, premultiplied by the layer's opacity.
layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 fragColor;

layout(std140, binding = 0) uniform Layer {
    mat4 mvp;
    vec4 params;
    vec4 shape;
    vec4 mask;
    vec4 source;
    vec4 border;
    vec4 key;
    vec4 adjust;
    vec4 wipe;
} layer;

layout(binding = 1) uniform sampler2D texY;
layout(binding = 2) uniform sampler2D texU; // NV12: interleaved UV in .rg
layout(binding = 3) uniform sampler2D texV;
layout(binding = 4) uniform sampler2D texA; // params.y 2: the picture's own transparency

float hash(vec2 p) { return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453); }
float noise(vec2 p)
{
    vec2 i = floor(p), f = fract(p);
    vec2 s = f * f * (3.0 - 2.0 * f);
    return mix(mix(hash(i), hash(i + vec2(1, 0)), s.x), mix(hash(i + vec2(0, 1)), hash(i + vec2(1, 1)), s.x), s.y);
}

// Where a wipe reaches each point: 0 where it starts to 1 where it ends (core::wipePatterns, from 1). The
// layer shows where this is under the wipe's progress. `asp` is the layer's width over its height, so round
// shapes stay round.
float wipeOrder(int w, vec2 p, float asp)
{
    const float PI = 3.14159265;
    vec2 c = (p - 0.5) * vec2(asp, 1.0); // from the middle, in heights
    float rmax = 0.5 * length(vec2(asp, 1.0));
    if (w == 1) return p.x;                       // wipe-right
    if (w == 2) return 1.0 - p.x;                 // wipe-left
    if (w == 3) return p.y;                       // wipe-down
    if (w == 4) return 1.0 - p.y;                 // wipe-up
    if (w == 5) return (p.x + p.y) * 0.5;         // wipe-diagonal
    if (w == 6) return length(c) / rmax;          // iris
    if (w == 7) return max(abs(p.x - 0.5), abs(p.y - 0.5)) * 2.0; // iris-box
    if (w == 8) return (abs(p.x - 0.5) + abs(p.y - 0.5));          // diamond
    if (w == 9) return fract(atan(c.x, -c.y) / (2.0 * PI) + 1.0);  // clock
    if (w == 10) return abs(p.x - 0.5) * 2.0;     // barn-vertical: doors opening from a line down the middle
    if (w == 11) return abs(p.y - 0.5) * 2.0;     // barn-horizontal
    if (w == 12) return fract(p.y * 8.0);         // blinds
    if (w == 13) return fract(p.x * 10.0);        // blinds-vertical
    if (w == 14) {                                // checker: every other square, then the rest
        vec2 cell = floor(p * vec2(8.0, 6.0));
        float odd = mod(cell.x + cell.y, 2.0);
        return odd * 0.5 + fract(p.x * 8.0) * 0.5;
    }
    if (w == 15) {                                // star: a five-pointed star growing from the middle
        float a = atan(c.y, c.x) + PI / 2.0;
        float k = cos(floor(0.5 + a / (2.0 * PI / 5.0)) * (2.0 * PI / 5.0) - a);
        float r = length(c) * mix(1.0, 0.45, 1.0 - k);
        return r / (rmax * 0.62);
    }
    if (w == 16) {                                // heart
        vec2 q = c * vec2(1.0, -1.0) * 1.2 + vec2(0.0, 0.25);
        float a = atan(q.x, q.y) / PI;
        float r = length(q);
        float h = abs(a);
        float d = (13.0 * h - 22.0 * h * h + 10.0 * h * h * h) / (6.0 - 5.0 * h);
        return r / max(d, 0.05) * 0.55;
    }
    if (w == 17) return hash(floor(p * vec2(16.0, 9.0)));          // mosaic: squares at random
    if (w == 18) {                                // panels: four strips sliding in turn, up and down
        float strip = floor(p.x * 4.0);
        float y = mod(strip, 2.0) < 0.5 ? p.y : 1.0 - p.y;
        return (strip + y) / 4.0;
    }
    if (w == 19) return min(abs(p.x - 0.5), abs(p.y - 0.5)) * 2.0; // cross: from the two middle lines out
    if (w == 20) {                                // spiral
        float a = fract(atan(c.y, c.x) / (2.0 * PI) + 1.0);
        float r = length(c) / rmax;
        return clamp((floor(r * 4.0 - a) + a) / 4.0, 0.0, 1.0);
    }
    if (w == 21) return atan(abs(c.x), -(p.y - 1.0)) / (PI * 0.5); // fan: from the bottom middle
    if (w == 22) return p.x + 0.06 * abs(fract(p.y * 10.0) - 0.5) - 0.03; // zigzag edge
    if (w == 23) return clamp(p.x * 0.6 + noise(p * 6.0) * 0.4, 0.0, 1.0); // ink: an organic, blotchy edge
    if (w == 24) return hash(floor(p * vec2(320.0, 180.0)));       // dither: pixel by pixel
    if (w == 25) return (p.x + (1.0 - p.y)) * 0.5;                 // peel: from the bottom-left corner
    if (w == 26) return 1.0 - length(c) / rmax;                    // iris-close: from the edges in
    if (w == 27) return length(c) / rmax + 0.08 * sin(atan(c.y, c.x) * 8.0); // radial-out: a wavy ring
    if (w == 28) {                                // triangle growing from the middle
        vec2 q = c * vec2(1.0, -1.0);
        return max(-q.y * 1.0, abs(q.x) * 0.866 + q.y * 0.5) / (rmax * 0.6);
    }
    if (w == 29) return abs(p.x - p.y);          // split-diagonal: from the diagonal out
    return 0.0;
}

void main()
{
    // A wipe: drawn only where the pattern has reached, with a soft edge.
    float wipeKeep = 1.0;
    if (layer.wipe.x > 0.5) {
        float asp = layer.shape.y / max(layer.shape.z, 1.0);
        float o = wipeOrder(int(layer.wipe.x + 0.5), uv, asp);
        float s = max(layer.wipe.z, 1e-4);
        float at = layer.wipe.y * (1.0 + s); // reaches past 1 so the end is wholly covered
        wipeKeep = 1.0 - smoothstep(at - s, at, o);
        if (wipeKeep <= 0.0) discard;
    }
    // A blur region: only inside the mask, in blocks.
    if (layer.mask.z > 0.0) {
        if (uv.x < layer.mask.x || uv.y < layer.mask.y || uv.x > layer.mask.x + layer.mask.z || uv.y > layer.mask.y + layer.mask.w)
            discard;
    }
    vec2 st = uv;
    if (layer.shape.w > 0.0) {
        vec2 cells = max(layer.shape.yz / layer.shape.w, vec2(1.0));
        st = (floor(uv * cells) + 0.5) / cells;
    }
    st = layer.source.xy + st * layer.source.zw;
    float y = texture(texY, st).r;
    bool nv12 = layer.params.y > 0.5 && layer.params.y < 1.5;
    vec2 c = nv12 ? texture(texU, st).rg : vec2(texture(texU, st).r, texture(texV, st).r);
    if (layer.params.z > 0.5) {
        c -= vec2(128.0 / 255.0);
    } else {
        y = (y - 16.0 / 255.0) * (255.0 / 219.0);
        c = (c - vec2(128.0 / 255.0)) * (255.0 / 224.0);
    }
    vec3 rgb;
    if (layer.params.w > 0.5) {
        rgb = vec3(y + 1.402 * c.y, y - 0.344136 * c.x - 0.714136 * c.y, y + 1.772 * c.x);
    } else {
        rgb = vec3(y + 1.5748 * c.y, y - 0.187324 * c.x - 0.468124 * c.y, y + 1.8556 * c.x);
    }
    float a = layer.params.x * wipeKeep;
    if (layer.params.y > 1.5) a *= texture(texA, st).r;
    // The page peel's curl: a light, then shaded band along the edge it lifts from.
    if (int(layer.wipe.x + 0.5) == 25 && layer.wipe.y > 0.0) {
        float o = (uv.x + (1.0 - uv.y)) * 0.5;
        float band = smoothstep(layer.wipe.y + 0.06, layer.wipe.y, o) * smoothstep(layer.wipe.y - 0.12, layer.wipe.y, o);
        rgb *= 1.0 - 0.35 * band;
    }
    // A colour key: see-through where the pixel's hue (the direction of its chroma) is near the key's,
    // however bright or dark (a backdrop in shadow goes too), with a soft edge. Greys and near-greys have no
    // hue to match and stay. What is left near the edge loses some colour, so no green fringe shows.
    if (layer.key.z > 0.0) {
        vec3 k = clamp(rgb, 0.0, 1.0);
        vec2 chroma = vec2(dot(k, vec3(-0.1146, -0.3854, 0.5)), dot(k, vec3(0.5, -0.4542, -0.0458)));
        float strength = length(chroma);
        float d = distance(chroma / max(strength, 1e-5), normalize(layer.key.xy));
        float keep = smoothstep(layer.key.z, layer.key.z + max(layer.key.w, 1e-4), d);
        keep = max(keep, 1.0 - smoothstep(0.03, 0.08, strength));
        a *= keep;
        float luma = dot(k, vec3(0.2126, 0.7152, 0.0722));
        rgb = mix(vec3(luma), rgb, mix(0.3, 1.0, keep));
    }
    // Colour adjustment, after the key (which looks at the colour as recorded): saturation away from grey,
    // contrast round mid-grey, then brightness.
    if (layer.adjust.w > 0.5) {
        float luma = dot(rgb, vec3(0.2126, 0.7152, 0.0722));
        rgb = mix(vec3(luma), rgb, 1.0 + layer.adjust.z);
        rgb = (rgb - 0.5) * (1.0 + layer.adjust.y) + 0.5;
        rgb = clamp(rgb + layer.adjust.x, 0.0, 1.0);
    }
    // Rounded corners: coverage of a rounded rectangle, antialiased over about a pixel. A border is the band
    // within its width of that edge.
    float r = max(0.0, min(layer.shape.x, 0.5 * min(layer.shape.y, layer.shape.z)));
    if (r > 0.0 || layer.border.w > 0.0) {
        vec2 halfSize = 0.5 * layer.shape.yz;
        vec2 q = abs(uv * layer.shape.yz - halfSize) - (halfSize - vec2(r));
        float d = length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - r;
        if (layer.border.w > 0.0) rgb = mix(rgb, layer.border.rgb, clamp(d + layer.border.w + 0.5, 0.0, 1.0));
        if (r > 0.0) a *= clamp(0.5 - d, 0.0, 1.0);
    }
    fragColor = vec4(clamp(rgb, 0.0, 1.0) * a, a);
}
