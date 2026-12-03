#version 440
// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
// Text rendered once into a premultiplied texture by the host, drawn with the shape's opacity.
layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 fragColor;

layout(std140, binding = 0) uniform Text {
    mat4 mvp;
    vec4 params;
} text;

layout(binding = 1) uniform sampler2D glyphs;

void main()
{
    fragColor = texture(glyphs, uv) * text.params.x;
}
