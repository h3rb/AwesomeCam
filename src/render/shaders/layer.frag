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
} layer;

layout(binding = 1) uniform sampler2D texY;
layout(binding = 2) uniform sampler2D texU; // NV12: interleaved UV in .rg
layout(binding = 3) uniform sampler2D texV;
layout(binding = 4) uniform sampler2D texA; // params.y 2: the picture's own transparency

void main()
{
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
    float a = layer.params.x;
    if (layer.params.y > 1.5) a *= texture(texA, st).r;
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
