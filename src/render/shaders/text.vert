#version 440
// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
layout(location = 0) in vec2 position; // 0..1
layout(location = 0) out vec2 uv;

layout(std140, binding = 0) uniform Text {
    mat4 mvp;
    vec4 params; // x opacity
} text;

void main()
{
    uv = position;
    gl_Position = text.mvp * vec4(position, 0.0, 1.0);
}
