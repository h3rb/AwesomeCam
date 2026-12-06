#version 440
// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
// YUV 4:2:0 (NV12 or three planes) to RGB, premultiplied by the layer's opacity.
layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 fragColor;

layout(std140, binding = 0) uniform Layer {
    mat4 mvp;
    vec4 params;
    vec4 shape;
    vec4 mask;
    vec4 source;
    vec4 border;
} layer;

layout(binding = 1) uniform sampler2D texY;
layout(binding = 2) uniform sampler2D texU; // NV12: interleaved UV in .rg
layout(binding = 3) uniform sampler2D texV;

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
    vec2 c = layer.params.y > 0.5 ? texture(texU, st).rg : vec2(texture(texU, st).r, texture(texV, st).r);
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
