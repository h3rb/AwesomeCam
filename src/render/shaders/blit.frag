#version 440
// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
// The source texture as it is; blending (with the pipeline's blend constant as the weight) does the rest.
layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 color;
layout(binding = 0) uniform sampler2D source;

void main()
{
    color = texture(source, uv);
}
