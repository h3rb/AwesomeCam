// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// The transitions the Modifiers palette offers. Each is a clip transition (core/Transitions.hpp: how the two
// clips meet) and, for many, an effect over the cut: a "transition" filter clip on the finished frame whose
// shader (written like a ShaderToy image shader, as the "shader" filter is) runs while the clips meet. The
// shader reads iTime (seconds into the transition) and iParams.w (its length), so it can build up to the cut
// and fall away after it. More can be added as files: see transitionFromJson.

#include "canawesome/core/CommandBus.hpp"

#include <map>
#include <string>

namespace canawesome::core {

// Shared by the effect shaders: how far through (0..1), and a bell that peaks at the cut.
#define CANAWESOME_TRANSITION_PRELUDE                                                                                  \
    "float tp() { return clamp(iTime / max(iParams.w, 0.01), 0.0, 1.0); }\n"                                       \
    "float bell() { return 1.0 - abs(tp() * 2.0 - 1.0); }\n"                                                       \
    "float hash(vec2 p) { return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453); }\n"                         \
    "float vnoise(vec2 p) { vec2 i = floor(p), f = fract(p); vec2 s = f * f * (3.0 - 2.0 * f);\n"                  \
    "    return mix(mix(hash(i), hash(i + vec2(1, 0)), s.x), mix(hash(i + vec2(0, 1)), hash(i + vec2(1, 1)), s.x), s.y); }\n" \
    "vec4 pic(vec2 uv) { return texture(iChannel0, clamp(uv, 0.0, 1.0)); }\n"

// The effect shaders, by name.
inline const std::map<std::string, std::string>& transitionEffects()
{
    static const std::map<std::string, std::string> effects = {
        {"blur", CANAWESOME_TRANSITION_PRELUDE R"(void mainImage(out vec4 o, in vec2 f)
{
    vec2 uv = f / iResolution.xy;
    float r = bell() * 0.025;
    vec4 s = vec4(0.0);
    for (int i = 0; i < 24; ++i) {
        float a = float(i) * 2.39996, d = sqrt(float(i) / 24.0) * r;
        s += pic(uv + vec2(cos(a), sin(a)) * d * vec2(iResolution.y / iResolution.x, 1.0));
    }
    o = s / 24.0;
})"},
        {"whipblur", CANAWESOME_TRANSITION_PRELUDE R"(void mainImage(out vec4 o, in vec2 f)
{
    vec2 uv = f / iResolution.xy;
    float r = pow(bell(), 1.5) * 0.18;
    vec4 s = vec4(0.0);
    for (int i = 0; i < 32; ++i) s += pic(uv + vec2((float(i) / 31.0 - 0.5) * r, 0.0));
    o = s / 32.0;
})"},
        {"punch", CANAWESOME_TRANSITION_PRELUDE R"(void mainImage(out vec4 o, in vec2 f)
{
    vec2 uv = f / iResolution.xy;
    float b = pow(bell(), 2.0);
    vec2 c = (uv - 0.5) / (1.0 + 0.45 * b) + 0.5;
    vec4 s = vec4(0.0);
    for (int i = 0; i < 16; ++i) s += pic(0.5 + (c - 0.5) * (1.0 - float(i) / 16.0 * 0.12 * b));
    o = s / 16.0;
})"},
        {"spinzoom", CANAWESOME_TRANSITION_PRELUDE R"(void mainImage(out vec4 o, in vec2 f)
{
    vec2 uv = f / iResolution.xy;
    float b = bell();
    float asp = iResolution.x / iResolution.y;
    vec4 s = vec4(0.0);
    for (int i = 0; i < 20; ++i) {
        float k = float(i) / 20.0;
        float a = (tp() < 0.5 ? 1.0 : -1.0) * b * (1.2 + 0.3 * k);
        vec2 q = (uv - 0.5) * vec2(asp, 1.0) / (1.0 + 0.8 * b * (1.0 + 0.2 * k));
        q = mat2(cos(a), -sin(a), sin(a), cos(a)) * q;
        s += pic(q / vec2(asp, 1.0) + 0.5);
    }
    o = s / 20.0;
})"},
        {"shake", CANAWESOME_TRANSITION_PRELUDE R"(void mainImage(out vec4 o, in vec2 f)
{
    vec2 uv = f / iResolution.xy;
    float b = pow(bell(), 1.5);
    float t = iTime * 38.0;
    vec2 d = (vec2(vnoise(vec2(t, 0.0)), vnoise(vec2(0.0, t))) - 0.5) * 0.09 * b;
    float a = (vnoise(vec2(t, t)) - 0.5) * 0.08 * b;
    vec2 q = (uv - 0.5) / (1.0 + 0.1 * b);
    q = mat2(cos(a), -sin(a), sin(a), cos(a)) * q + 0.5 + d;
    o = pic(q);
})"},
        {"flash", CANAWESOME_TRANSITION_PRELUDE R"(void mainImage(out vec4 o, in vec2 f)
{
    vec2 uv = f / iResolution.xy;
    float b = pow(bell(), mix(1.0, 4.0, iParams.x));
    o = mix(pic(uv), vec4(1.0), b);
})"},
        {"lumaflash", CANAWESOME_TRANSITION_PRELUDE R"(void mainImage(out vec4 o, in vec2 f)
{
    vec2 uv = f / iResolution.xy;
    float b = pow(bell(), 1.4);
    vec4 c = pic(uv);
    float l = dot(c.rgb, vec3(0.2126, 0.7152, 0.0722));
    vec3 lit = c.rgb * (1.0 + 3.0 * b) + vec3(smoothstep(0.3, 1.0, l) * 2.0 * b);
    o = vec4(clamp(lit, 0.0, 1.0), c.a);
})"},
        {"lightleak", CANAWESOME_TRANSITION_PRELUDE R"(void mainImage(out vec4 o, in vec2 f)
{
    vec2 uv = f / iResolution.xy;
    float b = bell();
    float t = iTime * 0.6;
    vec3 leak = vec3(1.0, 0.45, 0.15) * smoothstep(0.9, 0.0, length(uv - vec2(0.1 + 0.4 * t, 0.8)))
              + vec3(1.0, 0.8, 0.35) * smoothstep(0.7, 0.0, length(uv - vec2(0.9 - 0.3 * t, 0.25)))
              + vec3(0.9, 0.2, 0.35) * smoothstep(0.6, 0.0, abs(uv.x - 0.5 - 0.3 * sin(t * 2.0)));
    vec4 c = pic(uv);
    o = vec4(clamp(c.rgb + leak * 1.4 * b, 0.0, 1.0), c.a);
})"},
        {"filmburn", CANAWESOME_TRANSITION_PRELUDE R"(void mainImage(out vec4 o, in vec2 f)
{
    vec2 uv = f / iResolution.xy;
    float b = bell();
    float n = vnoise(uv * 4.0 + iTime * 0.7) * 0.6 + vnoise(uv * 11.0 - iTime) * 0.4;
    float burn = smoothstep(1.0 - b * 1.1, 1.05 - b * 1.1, n);
    vec3 edge = mix(vec3(1.0, 0.35, 0.05), vec3(1.0, 0.95, 0.75), burn);
    vec4 c = pic(uv);
    vec3 col = mix(c.rgb * (1.0 + 0.6 * b) + vec3(0.25, 0.08, 0.0) * b, edge, smoothstep(0.0, 1.0, burn));
    o = vec4(col, c.a);
})"},
        {"glitch", CANAWESOME_TRANSITION_PRELUDE R"(void mainImage(out vec4 o, in vec2 f)
{
    vec2 uv = f / iResolution.xy;
    float b = bell();
    float t = floor(iTime * 24.0);
    float row = floor(uv.y * 24.0);
    float shift = (hash(vec2(row, t)) - 0.5) * 0.25 * b * step(1.0 - b * 0.8, hash(vec2(t, row * 1.7)));
    vec2 q = uv + vec2(shift, 0.0);
    float s = 0.02 * b;
    o = vec4(pic(q + vec2(s, 0.0)).r, pic(q).g, pic(q - vec2(s, 0.0)).b, 1.0);
    if (hash(floor(uv * vec2(18.0, 12.0)) + t) > 1.0 - 0.12 * b) o.rgb = 1.0 - o.rgb;
})"},
        {"rgbsplit", CANAWESOME_TRANSITION_PRELUDE R"(void mainImage(out vec4 o, in vec2 f)
{
    vec2 uv = f / iResolution.xy;
    float s = 0.04 * pow(bell(), 1.3);
    vec2 d = (uv - 0.5) * s * 2.0 + vec2(s, 0.0);
    o = vec4(pic(uv + d).r, pic(uv).g, pic(uv - d).b, 1.0);
})"},
        {"pixelate", CANAWESOME_TRANSITION_PRELUDE R"(void mainImage(out vec4 o, in vec2 f)
{
    float px = 1.0 + floor(pow(bell(), 1.5) * 64.0);
    vec2 q = (floor(f / px) + 0.5) * px;
    o = pic(q / iResolution.xy);
})"},
        {"shatter", CANAWESOME_TRANSITION_PRELUDE R"(void mainImage(out vec4 o, in vec2 f)
{
    vec2 uv = f / iResolution.xy;
    float b = pow(bell(), 1.2);
    vec2 g = uv * vec2(7.0, 5.0);
    vec2 cell = floor(g);
    float best = 9.0, second = 9.0;
    vec2 owner = vec2(0.0);
    for (int y = -1; y <= 1; ++y) for (int x = -1; x <= 1; ++x) {
        vec2 c = cell + vec2(x, y);
        vec2 pt = c + vec2(hash(c), hash(c + 7.3));
        float d = length(g - pt);
        if (d < best) { second = best; best = d; owner = c; } else if (d < second) second = d;
    }
    vec2 dir = normalize(vec2(hash(owner + 1.1), hash(owner + 2.2)) - 0.5 + 1e-3);
    vec2 q = uv + dir * 0.08 * b * (0.4 + hash(owner));
    vec3 c = pic(q).rgb * (1.0 + 0.25 * b * (hash(owner + 3.3) - 0.5));
    float crack = smoothstep(0.06, 0.0, second - best) * b;
    o = vec4(mix(c, vec3(0.95), crack), 1.0);
})"},
        {"morph", CANAWESOME_TRANSITION_PRELUDE R"(void mainImage(out vec4 o, in vec2 f)
{
    vec2 uv = f / iResolution.xy;
    float b = bell();
    vec2 w = vec2(vnoise(uv * 3.0 + iTime * 0.4), vnoise(uv * 3.0 + 5.0 - iTime * 0.4)) - 0.5;
    o = pic(uv + w * 0.06 * b);
})"},
        {"rewind", CANAWESOME_TRANSITION_PRELUDE R"(void mainImage(out vec4 o, in vec2 f)
{
    vec2 uv = f / iResolution.xy;
    float b = bell();
    float t = iTime * 30.0;
    float band = step(0.92, fract(uv.y * 3.0 + t * 0.07));
    float tear = (vnoise(vec2(uv.y * 40.0, t)) - 0.5) * 0.08 * b + band * 0.05 * b;
    vec2 q = vec2(uv.x + tear + b * 0.15 * sin(uv.y * 3.0 + t), uv.y);
    vec4 c = pic(q);
    float lines = step(0.985, hash(vec2(floor(uv.y * 200.0), floor(t))));
    vec3 col = mix(c.rgb, vec3(1.0), (lines + band * 0.5) * b);
    col = mix(col, col * vec3(0.9, 1.05, 1.15), b);
    o = vec4(col, c.a);
})"},
        {"channel", CANAWESOME_TRANSITION_PRELUDE R"(void mainImage(out vec4 o, in vec2 f)
{
    vec2 uv = f / iResolution.xy;
    float b = smoothstep(0.0, 0.6, bell());
    float roll = (tp() < 0.5 ? tp() : tp() - 1.0) * 1.6 * b;
    vec4 c = pic(vec2(uv.x, fract(uv.y + roll)));
    float n = hash(floor(f / 2.0) + floor(iTime * 60.0));
    float bar = smoothstep(0.0, 0.02, abs(fract(uv.y + roll) - 0.5) - 0.48);
    o = vec4(mix(c.rgb * (1.0 - 0.6 * (1.0 - bar) * b), vec3(n), b * 0.85), 1.0);
})"},
        {"bars", CANAWESOME_TRANSITION_PRELUDE R"(void mainImage(out vec4 o, in vec2 f)
{
    vec2 uv = f / iResolution.xy;
    float b = smoothstep(0.0, 0.35, bell());
    // Seven colour bars over a strip of blue, black and white, as broadcasters showed when the signal went.
    vec3 bars[7] = vec3[7](vec3(0.75), vec3(0.75, 0.75, 0.0), vec3(0.0, 0.75, 0.75), vec3(0.0, 0.75, 0.0),
                           vec3(0.75, 0.0, 0.75), vec3(0.75, 0.0, 0.0), vec3(0.0, 0.0, 0.75));
    int i = int(clamp(floor(uv.x * 7.0), 0.0, 6.0));
    vec3 col = bars[i];
    float y = 1.0 - uv.y;
    if (y > 0.67 && y < 0.75) col = (i % 2 == 0) ? bars[6 - i] : vec3(0.0);
    if (y >= 0.75) col = uv.x < 0.18 ? vec3(0.0, 0.13, 0.3) : uv.x < 0.36 ? vec3(1.0) : uv.x < 0.54 ? vec3(0.2, 0.0, 0.42) : vec3(0.03);
    float n = hash(floor(f / 3.0) + floor(iTime * 50.0)) * 0.12;
    o = vec4(mix(pic(uv).rgb, col + n, b), 1.0);
})"},
        {"crtoff", CANAWESOME_TRANSITION_PRELUDE R"(void mainImage(out vec4 o, in vec2 f)
{
    vec2 uv = f / iResolution.xy;
    // Before the cut the picture squeezes to a bright line, then a dot; after it, the next one opens the same way.
    float q = tp() < 0.5 ? tp() * 2.0 : (1.0 - tp()) * 2.0;
    float h = max(1.0 - smoothstep(0.0, 0.7, q), 0.004);
    float w = 1.0 - smoothstep(0.7, 1.0, q) * 0.995;
    vec2 c = (uv - 0.5) / vec2(w, h) + 0.5;
    if (c.x < 0.0 || c.x > 1.0 || c.y < 0.0 || c.y > 1.0) { o = vec4(0.0, 0.0, 0.0, 1.0); return; }
    vec3 col = pic(c).rgb * (1.0 + 2.5 * smoothstep(0.3, 0.9, q)) + vec3(0.6, 0.7, 0.8) * smoothstep(0.6, 1.0, q);
    o = vec4(clamp(col, 0.0, 1.0), 1.0);
})"},
        {"ripple", CANAWESOME_TRANSITION_PRELUDE R"(void mainImage(out vec4 o, in vec2 f)
{
    vec2 uv = f / iResolution.xy;
    float b = bell();
    vec2 c = uv - 0.5;
    float r = length(c * vec2(iResolution.x / iResolution.y, 1.0));
    vec2 q = uv + normalize(c + 1e-4) * sin(r * 40.0 - iTime * 12.0) * 0.012 * b;
    o = pic(q);
})"},
        {"vhs", CANAWESOME_TRANSITION_PRELUDE R"(void mainImage(out vec4 o, in vec2 f)
{
    vec2 uv = f / iResolution.xy;
    float b = bell();
    float t = iTime * 20.0;
    float band = smoothstep(0.1, 0.0, abs(fract(uv.y * 0.7 - iTime * 0.9) - 0.5)) * b;
    float jit = (vnoise(vec2(uv.y * 80.0, t)) - 0.5) * 0.02 * b + band * 0.06;
    vec2 q = vec2(uv.x + jit, uv.y);
    vec3 col = vec3(pic(q + vec2(0.006 * b, 0.0)).r, pic(q).g, pic(q - vec2(0.006 * b, 0.0)).b);
    col = mix(col, vec3(hash(floor(f / 2.0) + t)), band * 0.7);
    o = vec4(col, 1.0);
})"},
        {"zoomblur", CANAWESOME_TRANSITION_PRELUDE R"(void mainImage(out vec4 o, in vec2 f)
{
    vec2 uv = f / iResolution.xy;
    float b = bell();
    vec4 s = vec4(0.0);
    for (int i = 0; i < 24; ++i) s += pic(0.5 + (uv - 0.5) * (1.0 - float(i) / 24.0 * 0.35 * b));
    o = s / 24.0;
})"},
        {"swirl", CANAWESOME_TRANSITION_PRELUDE R"(void mainImage(out vec4 o, in vec2 f)
{
    vec2 uv = f / iResolution.xy;
    float asp = iResolution.x / iResolution.y;
    vec2 c = (uv - 0.5) * vec2(asp, 1.0);
    float r = length(c);
    float a = bell() * 6.0 * smoothstep(0.7, 0.0, r);
    c = mat2(cos(a), -sin(a), sin(a), cos(a)) * c;
    o = pic(c / vec2(asp, 1.0) + 0.5);
})"},
        {"dreamy", CANAWESOME_TRANSITION_PRELUDE R"(void mainImage(out vec4 o, in vec2 f)
{
    vec2 uv = f / iResolution.xy;
    float b = bell();
    vec2 q = uv + vec2(sin(uv.y * 24.0 + iTime * 6.0) * 0.012 * b, 0.0);
    vec4 s = vec4(0.0);
    for (int i = 0; i < 12; ++i) {
        float a = float(i) * 2.39996;
        s += pic(q + vec2(cos(a), sin(a)) * 0.008 * b * sqrt(float(i)));
    }
    s /= 12.0;
    o = vec4(clamp(s.rgb + 0.25 * b, 0.0, 1.0), s.a);
})"},
    };
    return effects;
}

// The same helpers for a user's own effect (a transitions-folder file's "code").
inline const char* transitionPrelude() { return CANAWESOME_TRANSITION_PRELUDE; }

#undef CANAWESOME_TRANSITION_PRELUDE

// The transitions offered, in groups: name, group, tip, the clip transition (`type`), its usual length, and the
// effect over the cut (empty: none) with its settings p1..p3 (iParams.xyz).
inline const Json& transitionCatalog()
{
    static const Json catalog = Json::parse(R"catalog([
      {"name":"Cross dissolve","group":"Dissolves","type":"dissolve","duration":0.8,"tip":"One picture melts into the next: the classic soft change."},
      {"name":"Fade in / out","group":"Dissolves","type":"fade","duration":1.0,"tip":"From black at a clip's start, or to black at its end. Between two clips it dips through black."},
      {"name":"Dip to black","group":"Dissolves","type":"fade","duration":1.0,"tip":"Down to black and up into the next shot: a pause, or time passing."},
      {"name":"Dip to white","group":"Dissolves","type":"dissolve","duration":1.0,"effect":"flash","p1":0,"tip":"Through white to the next shot: a memory, a dream, a reveal."},
      {"name":"Blur dissolve","group":"Dissolves","type":"dissolve","duration":1.0,"effect":"blur","tip":"The picture goes soft, changes and comes back into focus."},
      {"name":"Luma flash","group":"Dissolves","type":"dissolve","duration":0.7,"effect":"lumaflash","tip":"The bright parts bloom and burn out into the next shot."},
      {"name":"Ripple dissolve","group":"Dissolves","type":"dissolve","duration":1.2,"effect":"ripple","tip":"Rings spread across the picture as it changes, like a stone in water."},
      {"name":"Dreamy flashback","group":"Dissolves","type":"dissolve","duration":1.6,"effect":"dreamy","tip":"Wavy, soft and bright: the old film and TV way into a flashback."},
      {"name":"Morph","group":"Dissolves","type":"dissolve","duration":1.0,"effect":"morph","tip":"The two pictures bend into each other. Best between two similar shots."},
      {"name":"Dither dissolve","group":"Dissolves","type":"dither","duration":0.8,"tip":"Pixel by pixel, at random: the dissolve of early computers and games."},
      {"name":"Match cut","group":"Cuts","type":"dissolve","duration":0.1,"tip":"A cut between two shots that match in shape or movement, with two frames of blend to hide the join."},
      {"name":"Cutaway","group":"Cuts","type":"cut","duration":0.1,"tip":"A straight cut. For a cutaway, put the other shot on a track above and cut back to the first."},
      {"name":"Flash frame","group":"Cuts","type":"cut","duration":0.3,"effect":"flash","p1":1,"tip":"A frame or two of white on the cut: a camera flash, a jolt."},
      {"name":"Shake / impact","group":"Cuts","type":"cut","duration":0.6,"effect":"shake","tip":"The picture jolts on the cut, as if something hit the camera."},
      {"name":"Punch zoom","group":"Cuts","type":"cut","duration":0.5,"effect":"punch","tip":"A sudden zoom in on the cut, for emphasis or a punchline."},
      {"name":"Slide","group":"Motion","type":"slide","duration":0.6,"tip":"The next shot slides in from the right, over this one."},
      {"name":"Slide left","group":"Motion","type":"slide-left","duration":0.6,"tip":"The next shot slides in from the left."},
      {"name":"Slide up","group":"Motion","type":"slide-up","duration":0.6,"tip":"The next shot slides up from the bottom."},
      {"name":"Slide down","group":"Motion","type":"slide-down","duration":0.6,"tip":"The next shot drops in from the top."},
      {"name":"Push","group":"Motion","type":"push","duration":0.6,"tip":"The next shot pushes this one out to the left."},
      {"name":"Push right","group":"Motion","type":"push-right","duration":0.6,"tip":"The next shot pushes this one out to the right."},
      {"name":"Push up","group":"Motion","type":"push-up","duration":0.6,"tip":"The next shot pushes this one up and out."},
      {"name":"Push down","group":"Motion","type":"push-down","duration":0.6,"tip":"The next shot pushes this one down and out."},
      {"name":"Whip pan","group":"Motion","type":"whip","duration":0.45,"effect":"whipblur","tip":"A fast swing of the camera, blurred, landing on the next shot."},
      {"name":"Zoom","group":"Motion","type":"zoom","duration":0.7,"tip":"This shot grows and fades as the next one grows into place."},
      {"name":"Zoom blur","group":"Motion","type":"dissolve","duration":0.7,"effect":"zoomblur","tip":"A rush toward the middle of the picture as it changes."},
      {"name":"Spin zoom","group":"Motion","type":"cut","duration":0.7,"effect":"spinzoom","tip":"Spins and zooms into the cut and out of it: a favourite of travel and music videos."},
      {"name":"Spin","group":"Motion","type":"spin","duration":0.8,"tip":"The next shot spins in from the middle."},
      {"name":"Swirl","group":"Motion","type":"dissolve","duration":1.0,"effect":"swirl","tip":"The picture twists like water down a drain and untwists as the next."},
      {"name":"Stretch","group":"Motion","type":"stretch","duration":0.6,"tip":"The next shot stretches open from a line down the middle."},
      {"name":"Card flip","group":"Motion","type":"flip","duration":0.8,"tip":"The picture turns over like a card, showing the next shot on its back."},
      {"name":"Cube spin","group":"Motion","type":"cube","duration":1.0,"tip":"The two shots on the faces of a turning cube."},
      {"name":"Door swing","group":"Motion","type":"swing","duration":0.8,"tip":"The next shot swings in like a door on its hinge."},
      {"name":"Wipe","group":"Wipes","type":"wipe-right","duration":0.7,"tip":"An edge sweeps across from the left, bringing in the next shot."},
      {"name":"Wipe left","group":"Wipes","type":"wipe-left","duration":0.7,"tip":"An edge sweeps across from the right."},
      {"name":"Wipe down","group":"Wipes","type":"wipe-down","duration":0.7,"tip":"An edge sweeps down from the top."},
      {"name":"Wipe up","group":"Wipes","type":"wipe-up","duration":0.7,"tip":"An edge sweeps up from the bottom."},
      {"name":"Diagonal wipe","group":"Wipes","type":"wipe-diagonal","duration":0.7,"tip":"An edge sweeps from one corner to the other."},
      {"name":"Clock wipe","group":"Wipes","type":"clock","duration":1.0,"tip":"A hand sweeps round like a clock's, the space-opera favourite."},
      {"name":"Iris","group":"Wipes","type":"iris","duration":0.8,"tip":"A circle opens from the middle onto the next shot."},
      {"name":"Iris close","group":"Wipes","type":"iris-close","duration":0.8,"tip":"A circle closes in from the edges, as at the end of an old cartoon."},
      {"name":"Box iris","group":"Wipes","type":"iris-box","duration":0.8,"tip":"A square opens from the middle."},
      {"name":"Diamond wipe","group":"Wipes","type":"diamond","duration":0.8,"tip":"A diamond opens from the middle."},
      {"name":"Star wipe","group":"Wipes","type":"star","duration":0.9,"tip":"A five-pointed star opens from the middle: the cult classic."},
      {"name":"Heart wipe","group":"Wipes","type":"heart","duration":0.9,"tip":"A heart opens from the middle."},
      {"name":"Triangle wipe","group":"Wipes","type":"triangle","duration":0.8,"tip":"A triangle opens from the middle."},
      {"name":"Wavy iris","group":"Wipes","type":"radial-out","duration":0.9,"tip":"A ring with a wavy edge opens from the middle."},
      {"name":"Barn doors","group":"Wipes","type":"barn-vertical","duration":0.8,"tip":"Two doors open from a line down the middle."},
      {"name":"Barn doors (across)","group":"Wipes","type":"barn-horizontal","duration":0.8,"tip":"Two doors open from a line across the middle."},
      {"name":"Split (cross)","group":"Wipes","type":"cross","duration":0.8,"tip":"Opens from a cross through the middle into four panels."},
      {"name":"Split (diagonal)","group":"Wipes","type":"split-diagonal","duration":0.8,"tip":"Opens from the diagonal out to two corners."},
      {"name":"Split panels","group":"Wipes","type":"panels","duration":1.0,"tip":"Four strips slide in turn, up and down."},
      {"name":"Venetian blinds","group":"Wipes","type":"blinds","duration":0.8,"tip":"Slats turn open across the picture."},
      {"name":"Vertical blinds","group":"Wipes","type":"blinds-vertical","duration":0.8,"tip":"Upright slats turn open."},
      {"name":"Checkerboard","group":"Wipes","type":"checker","duration":0.9,"tip":"Every other square, then the rest."},
      {"name":"Mosaic","group":"Wipes","type":"mosaic","duration":0.9,"tip":"Squares of the next shot appear at random."},
      {"name":"Spiral wipe","group":"Wipes","type":"spiral","duration":1.0,"tip":"A spiral sweeps out from the middle."},
      {"name":"Fan wipe","group":"Wipes","type":"fan","duration":0.8,"tip":"Opens like a fan from the bottom middle."},
      {"name":"Zigzag wipe","group":"Wipes","type":"zigzag","duration":0.7,"tip":"A saw-toothed edge sweeps across."},
      {"name":"Ink bleed","group":"Wipes","type":"ink","duration":1.1,"tip":"The next shot spreads across like ink soaking into paper."},
      {"name":"Page peel","group":"Wipes","type":"peel","duration":1.0,"tip":"The picture lifts away from a corner like a page."},
      {"name":"Drop in","group":"Entrances & exits","type":"drop-in","duration":0.7,"tip":"Falls from above and lands with a bounce. At a clip's end it drops away below."},
      {"name":"Drop out","group":"Entrances & exits","type":"drop-out","duration":0.7,"tip":"Drops away below at a clip's end, or rises up into place at its start."},
      {"name":"Slide through","group":"Entrances & exits","type":"slide-through","duration":0.8,"tip":"Slides in from one side, and out the other side at the end."},
      {"name":"Drift in","group":"Entrances & exits","type":"drift","duration":1.4,"tip":"Floats gently into place while it fades up; drifts on and away at the end."},
      {"name":"Paper fall","group":"Entrances & exits","type":"paper-fall","duration":1.2,"tip":"Flutters down like a sheet of paper, rocking side to side as it settles."},
      {"name":"Paper pile","group":"Entrances & exits","type":"paper-pile","duration":0.7,"tip":"Tossed onto the pile: lands at a slight angle with a little slide, like a photo on a desk."},
      {"name":"Roll in / out","group":"Entrances & exits","type":"roll","duration":1.0,"tip":"Unfurls like a scroll from a roll at the top, and curls back up at the end."},
      {"name":"Fold / unfold","group":"Entrances & exits","type":"fold","duration":0.9,"tip":"Unfolds out of its middle crease like a letter, and folds shut at the end."},
      {"name":"Light leak","group":"Stylized","type":"dissolve","duration":1.2,"effect":"lightleak","tip":"Warm light spills over the film as it changes."},
      {"name":"Film burn","group":"Stylized","type":"cut","duration":1.0,"effect":"filmburn","tip":"The film burns through to white and the next shot."},
      {"name":"Glitch","group":"Stylized","type":"cut","duration":0.6,"effect":"glitch","tip":"The picture breaks into shifted blocks and split colour on the cut."},
      {"name":"RGB split","group":"Stylized","type":"cut","duration":0.5,"effect":"rgbsplit","tip":"The red, green and blue pull apart and snap back."},
      {"name":"Pixelate","group":"Stylized","type":"dissolve","duration":0.8,"effect":"pixelate","tip":"Into big pixels and back out as the next shot."},
      {"name":"Broken glass","group":"Stylized","type":"cut","duration":1.0,"effect":"shatter","tip":"The picture cracks into shards that shift as the next shot shows through."},
      {"name":"VHS tracking","group":"Stylized","type":"cut","duration":0.8,"effect":"vhs","tip":"A tape's tracking goes on the cut: jitter, a noise band and split colour."},
      {"name":"Rewind / fast-forward","group":"Stylized","type":"cut","duration":0.8,"effect":"rewind","tip":"A tape whipping back or forward: tearing lines and streaks."},
      {"name":"Channel change","group":"Stylized","type":"cut","duration":0.6,"effect":"channel","tip":"A flick of the dial: static and a rolling picture."},
      {"name":"Signal drop to colour bars","group":"Stylized","type":"cut","duration":1.2,"effect":"bars","tip":"The signal drops to colour bars and comes back as the next shot."},
      {"name":"CRT power off","group":"Stylized","type":"cut","duration":1.0,"effect":"crtoff","tip":"The picture collapses to a line and a dot like an old tube set, and the next one opens out."}
    ])catalog");
    return catalog;
}

// The filter for a catalog entry's effect over the cut, for a transition `seconds` long (null when it has none).
inline Json transitionEffectFilter(const Json& entry, double seconds)
{
    std::string code = entry.value("code", std::string());
    if (!code.empty()) {
        code = transitionPrelude() + code;
    } else {
        const auto it = transitionEffects().find(entry.value("effect", std::string()));
        if (it == transitionEffects().end()) return nullptr;
        code = it->second;
    }
    return Json{{"type", "transition"}, {"code", code}, {"duration", seconds},
                {"p1", entry.value("p1", 0.5)}, {"p2", entry.value("p2", 0.5)}, {"p3", entry.value("p3", 0.5)}};
}

} // namespace canawesome::core
