// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "awesomecam/core/CommandBus.hpp"

#include <algorithm>
#include <array>
#include <stdexcept>
#include <cmath>
#include <string>
#include <vector>

namespace awesomecam::core {

// Full-screen filters. A filter clip (plugin "filter") sits on a filter track and, while it plays, runs its
// list of filters, in order, over part of the picture:
//   below  everything on the tracks under the filter track (an adjustment layer)
//   above  everything on the tracks over it (callouts included)
//   layer  only the nearest video track under it; several such clips over one track run in track order
//   frame  the whole finished frame, captions included
// Each filter is {"type": ..., its params ..., "mix": 0..1}. Params not given take their defaults.

// One setting of a filter. A choice is a whole number from 0 to max, each named in `choices` (separated by |).
// A colour is "#rrggbb".
struct FilterParam {
    const char* name;
    const char* label;
    double min = 0;
    double max = 1;
    double def = 0;
    const char* tip = "";
    const char* choices = nullptr; // a choice: "Ellipse|Circle|Border"
    bool color = false;
    const char* colorDef = "#ffffff";
    bool text = false;       // text: shader code, or a picture's path
    const char* textDef = "";
};

// The most text a text setting holds (a shader's code).
inline constexpr std::size_t kMaxFilterText = 64 * 1024;

// A user shader (the "shader" filter), written like a ShaderToy image shader. Effects.cpp wraps it.
inline const char* const kDefaultUserShader = R"(// name: Ripple from the centre
// Your own filter, written like a ShaderToy image shader:
//   iChannel0    the picture: texture(iChannel0, uv), uv 0..1 from the bottom left
//   iChannel1    the picture chosen under "Picture" (a texture, a height map...)
//   iResolution  the frame's size in pixels      iTime  seconds into the clip
//   iParams      Settings 1 to 4 as x, y, z, w (each 0..1)
//   iColor       the Colour setting, as rgb
// A line "// p1: Name" (p1 to p4, color, image) names that setting in the inspector.
// p1: Wave count
// p2: Wave height
// p3: Tint
// color: Tint colour
void mainImage(out vec4 fragColor, in vec2 fragCoord)
{
    vec2 uv = fragCoord / iResolution.xy;
    vec2 d = uv - 0.5;
    float r = length(d * vec2(iResolution.x / iResolution.y, 1.0));
    float wave = sin(r * 80.0 * iParams.x - iTime * 6.0) * 0.02 * iParams.y;
    vec4 c = texture(iChannel0, uv + normalize(d + 1e-5) * wave);
    fragColor = vec4(mix(c.rgb, c.rgb * iColor.rgb, iParams.z), c.a);
}
)";

// The "heightmap" filter: a picture read as a relief that bends the picture under it and catches the light.
// Decolor (iParams: amount, style 0 plain / 1 VHS, bleed, soft; iColor.r: noise).
inline const char* const kDecolorShader = R"(float h(vec2 p) { return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453); }
void mainImage(out vec4 fragColor, in vec2 fragCoord)
{
    vec2 uv = fragCoord / iResolution.xy;
    vec2 px = 1.0 / iResolution.xy;
    vec4 c = texture(iChannel0, uv);
    float amount = iParams.x;
    if (iParams.y < 0.5) {
        float l = dot(c.rgb, vec3(0.2126, 0.7152, 0.0722));
        fragColor = vec4(mix(c.rgb, vec3(l), amount), c.a);
        return;
    }
    // VHS: luma a little soft, chroma much softer and smeared to the right, washed out; blacks lifted.
    float soft = iParams.w * 2.5;
    vec3 yiq = vec3(0.0);
    float lw = 0.0;
    for (int i = -3; i <= 3; ++i) {
        float w = exp(-float(i * i) / max(soft * soft + 0.01, 0.01));
        vec3 s = texture(iChannel0, uv + vec2(float(i) * px.x, 0.0)).rgb;
        yiq.x += dot(s, vec3(0.299, 0.587, 0.114)) * w;
        lw += w;
    }
    yiq.x /= lw;
    vec2 iq = vec2(0.0);
    float cw = 0.0;
    float bleed = 2.0 + iParams.z * 14.0;
    for (int i = 0; i < 12; ++i) {
        float t = float(i) / 11.0;
        float w = 1.0 - t * 0.6;
        vec3 s = texture(iChannel0, uv - vec2(t * bleed * px.x * 2.0, 0.0)).rgb;
        iq += vec2(dot(s, vec3(0.596, -0.274, -0.322)), dot(s, vec3(0.211, -0.523, 0.312))) * w;
        cw += w;
    }
    iq /= cw;
    iq *= 1.0 - amount * 0.85;
    yiq.x = mix(yiq.x, 0.07 + yiq.x * 0.88, amount);
    vec3 rgb = vec3(yiq.x + 0.956 * iq.x + 0.621 * iq.y, yiq.x - 0.272 * iq.x - 0.647 * iq.y, yiq.x - 1.106 * iq.x + 1.703 * iq.y);
    rgb += vec3(0.02, 0.0, 0.03) * amount; // tape's faint magenta-blue cast
    float noise = iColor.r;
    float n = h(floor(fragCoord / 2.0) + floor(iTime * 30.0)) - 0.5;
    float line = step(0.996, h(vec2(floor(uv.y * 240.0), floor(iTime * 12.0))));
    rgb += n * 0.08 * noise + line * 0.25 * noise;
    fragColor = vec4(clamp(rgb, 0.0, 1.0), c.a);
}
)";

inline const char* const kHeightmapShader = R"(float height(vec2 p) { return dot(texture(iChannel1, p).rgb, vec3(0.299, 0.587, 0.114)); }
void mainImage(out vec4 fragColor, in vec2 fragCoord)
{
    vec2 uv = fragCoord / iResolution.xy;
    float tile = max(iColor.a, 0.05);
    vec2 t = fract(uv * tile);
    vec2 e = vec2(1.5 / 1024.0);
    float hx = height(t + vec2(e.x, 0.0)) - height(t - vec2(e.x, 0.0));
    float hy = height(t + vec2(0.0, e.y)) - height(t - vec2(0.0, e.y));
    vec3 n = normalize(vec3(-hx * 40.0, -hy * 40.0, 1.0));
    vec4 c = texture(iChannel0, uv + n.xy * iParams.x * 0.06);
    float a = iParams.w * 6.2831853;
    vec3 l = normalize(vec3(cos(a), sin(a), 0.9));
    vec3 h = normalize(l + vec3(0.0, 0.0, 1.0));
    float spec = pow(max(dot(n, h), 0.0), mix(4.0, 240.0, iParams.z)) * iParams.y * 2.0;
    fragColor = vec4(c.rgb + iColor.rgb * spec * max(c.a, 0.001), c.a);
}
)";

// Face effects: built-in shaders that follow the faces found in the video under them (faces.find). The shader
// wrapper gives every user shader hasFace(i), faceEyes(i) (both eyes, xy and zw) and faceMouth(i) (the mouth's
// corners), i 0 or 1, in uv like fragCoord / iResolution.xy.
inline const char* const kFaceBlurShader = R"(void mainImage(out vec4 fragColor, in vec2 fragCoord)
{
    vec2 uv = fragCoord / iResolution.xy;
    vec4 c = texture(iChannel0, uv);
    float inside = 0.0;
    for (int i = 0; i < FACES; ++i) {
        if (!hasFace(i)) continue;
        vec4 e = faceEyes(i) * iResolution.xyxy;
        vec4 m = faceMouth(i) * iResolution.xyxy;
        float d = distance(e.xy, e.zw);
        vec2 centre = mix((e.xy + e.zw) * 0.5, (m.xy + m.zw) * 0.5, 0.35);
        vec2 r = vec2(1.3, 1.75) * d * (1.0 + iParams.z);
        inside = max(inside, 1.0 - smoothstep(0.85, 1.0, length((fragCoord - centre) / r)));
    }
    if (inside <= 0.0) { fragColor = c; return; }
    float cell = mix(6.0, 48.0, iParams.y) * iResolution.y / 1080.0;
    vec4 hidden = vec4(0.0);
    if (iParams.x < 0.5) {
        hidden = texture(iChannel0, (floor(fragCoord / cell) + 0.5) * cell / iResolution.xy);
    } else {
        for (int y = -3; y <= 3; ++y)
            for (int x = -3; x <= 3; ++x) hidden += texture(iChannel0, (fragCoord + vec2(float(x), float(y)) * cell * 0.4) / iResolution.xy);
        hidden /= 49.0;
    }
    fragColor = mix(c, hidden, inside);
}
)";

inline const char* const kFaceEyesShader = R"(void mainImage(out vec4 fragColor, in vec2 fragCoord)
{
    vec2 uv = fragCoord / iResolution.xy;
    vec4 o = texture(iChannel0, uv);
    for (int i = 0; i < FACES; ++i) {
        if (!hasFace(i)) continue;
        vec4 e = faceEyes(i) * iResolution.xyxy;
        vec2 axis = normalize(e.zw - e.xy);
        vec2 up = vec2(-axis.y, axis.x);
        float r = distance(e.xy, e.zw) * mix(0.18, 0.6, iParams.x);
        for (int k = 0; k < 2; ++k) {
            vec2 eye = k == 0 ? e.xy : e.zw;
            vec2 q = fragCoord - eye;
            q = vec2(dot(q, axis), dot(q, up)) / r;
            if (iColor.a > 0.5) {
                // The chosen picture, square on the eye and turned with the face.
                vec2 t = q * 0.5 + 0.5;
                if (t.x >= 0.0 && t.x <= 1.0 && t.y >= 0.0 && t.y <= 1.0) {
                    vec4 s = texture(iChannel1, t);
                    o.rgb = o.rgb * (1.0 - s.a) + s.rgb;
                }
            } else {
                // Googly eyes: a white disc with a black rim and a pupil that rolls about.
                float l = length(q);
                float white = 1.0 - smoothstep(0.95, 1.0, l);
                float rim = smoothstep(0.86, 0.93, l);
                float seed = float(i * 2 + k) * 1.7;
                vec2 look = vec2(sin(iTime * 3.1 + seed), cos(iTime * 2.3 + seed * 1.3)) * 0.45 * iParams.y + vec2(0.0, -0.35) * (1.0 - iParams.y);
                float pupil = 1.0 - smoothstep(0.38, 0.44, length(q - look));
                o.rgb = mix(o.rgb, mix(vec3(1.0), vec3(0.02), max(rim, pupil)), white);
            }
        }
    }
    fragColor = o;
}
)";

inline const char* const kBigEyesShader = R"(void mainImage(out vec4 fragColor, in vec2 fragCoord)
{
    vec2 p = fragCoord;
    for (int i = 0; i < FACES; ++i) {
        if (!hasFace(i)) continue;
        vec4 e = faceEyes(i) * iResolution.xyxy;
        float radius = distance(e.xy, e.zw) * 0.5;
        for (int k = 0; k < 2; ++k) {
            vec2 eye = k == 0 ? e.xy : e.zw;
            vec2 q = p - eye;
            float l = length(q) / radius;
            if (l < 1.0) p = eye + q * mix(1.0, smoothstep(0.0, 1.0, l) * 0.6 + 0.4 * l, iParams.x);
        }
    }
    fragColor = texture(iChannel0, p / iResolution.xy);
}
)";

inline const char* const kLipsShader = R"(void mainImage(out vec4 fragColor, in vec2 fragCoord)
{
    vec2 uv = fragCoord / iResolution.xy;
    vec4 c = texture(iChannel0, uv);
    vec3 o = c.rgb;
    for (int i = 0; i < FACES; ++i) {
        if (!hasFace(i)) continue;
        vec4 m = faceMouth(i) * iResolution.xyxy;
        vec2 axis = normalize(m.zw - m.xy);
        vec2 up = vec2(-axis.y, axis.x);
        float w = distance(m.xy, m.zw) * 0.5;
        vec2 q = fragCoord - (m.xy + m.zw) * 0.5;
        vec2 r = vec2(dot(q, axis) / (w * 1.12), dot(q, up) / (w * mix(0.35, 0.8, iParams.z)));
        float inside = 1.0 - smoothstep(0.65, 1.0, length(r));
        // Lips are redder than the skin round them: with Only the lips up, the rest keeps its colour.
        float red = clamp((c.r - max(c.g, c.b)) * 5.0, 0.0, 1.0);
        float k = inside * mix(1.0, red, iParams.y) * iParams.x;
        float l = dot(c.rgb, vec3(0.299, 0.587, 0.114));
        vec3 tinted = iColor.rgb * l * 1.7;
        o = mix(o, clamp(tinted, 0.0, 1.0), k);
    }
    fragColor = vec4(o, c.a);
}
)";

// The "depthblur" filter: a depth map chooses how blurred each point is (iParams: focus, in-focus band, radius in
// output pixels, highlight boost; iColor.a 1 when white is far).
inline const char* const kDepthBlurShader = R"(float depthAt(vec2 p)
{
    float d = dot(texture(iChannel1, p).rgb, vec3(0.299, 0.587, 0.114));
    return iColor.a > 0.5 ? 1.0 - d : d;
}
float blurAt(vec2 p) { return clamp((abs(depthAt(p) - iParams.x) - iParams.y * 0.5) * 4.0, 0.0, 1.0) * iParams.z; }
void mainImage(out vec4 fragColor, in vec2 fragCoord)
{
    vec2 uv = fragCoord / iResolution.xy;
    float coc = blurAt(uv);
    vec4 centre = texture(iChannel0, uv);
    if (coc < 0.5) { fragColor = centre; return; }
    vec3 sum = vec3(0.0);
    float alpha = 0.0, total = 0.0;
    for (int i = 0; i < 64; ++i) {
        float r = sqrt((float(i) + 0.5) / 64.0) * coc;
        float a = float(i) * 2.3999632;
        vec2 q = uv + vec2(cos(a), sin(a)) * r / iResolution.xy;
        vec4 s = texture(iChannel0, q);
        // A sharp point in front does not smear over its blurred surroundings.
        float w = clamp(blurAt(q) - r + 1.0, 0.0, 1.0) + 0.02;
        w *= 1.0 + iParams.w * 6.0 * pow(max(max(s.r, s.g), s.b), 6.0);
        sum += s.rgb * w;
        alpha += s.a * w;
        total += w;
    }
    fragColor = vec4(sum / total, alpha / total);
}
)";

struct FilterType {
    const char* type;
    const char* label;
    const char* group; // Look, Retro, Distort, Blur, Light, Stylize, Key, Custom
    const char* tip;
    std::vector<FilterParam> params;
};

// The settings every particle effect made of separate particles has, with this effect's defaults.
struct ParticleDefaults {
    double amount, size, speed, direction, wander, depth, layers, opacity, variety, twinkle, spin, blend;
    const char* color;
};

inline std::vector<FilterParam> particleParams(const ParticleDefaults& d)
{
    using P = FilterParam;
    return {P{"amount", "Amount", 0, 1, d.amount, "How many particles."},
            P{"size", "Size", 1, 120, d.size, "How big each particle is, in canvas pixels."},
            P{"speed", "Speed", 0, 1500, d.speed, "How fast they travel, in canvas pixels a second."},
            P{"direction", "Direction (°)", 0, 360, d.direction, "Where they travel: 0 right, 90 down, 180 left, 270 up."},
            P{"wander", "Wander", 0, 1, d.wander, "How much each one drifts about on its way."},
            P{"depth", "Depth", 0, 1, d.depth, "How much nearer particles are bigger, faster and more out of focus than far ones."},
            P{"layers", "Depth layers", 0, 2, d.layers, "How many layers of particles at different distances.", "One|Two|Three"},
            P{"color", "Colour", 0, 0, 0, "Their colour.", nullptr, true, d.color},
            P{"opacity", "Opacity", 0, 1, d.opacity, "How strongly they show."},
            P{"variety", "Colour variety", 0, 1, d.variety, "How much their colours differ from one another."},
            P{"twinkle", "Twinkle", 0, 1, d.twinkle, "How much they brighten and fade as they go."},
            P{"spin", "Spin", 0, 1, d.spin, "How fast flakes and confetti turn."},
            P{"blend", "Blend", 0, 2, d.blend, "How they mix with the picture: Normal covers it, Screen and Add only brighten it, as "
                                                "light does (best for glowing particles).", "Normal|Screen|Add"}};
}

inline const std::vector<FilterType>& filterTypes()
{
    using P = FilterParam;
    static const std::vector<FilterType> types = {
        // Colour.
        {"grayscale", "Greyscale", "Colour", "Takes the colour out, all or partly.", {P{"amount", "Amount", 0, 1, 1, "How much colour goes: 1 leaves only grey."}}},
        {"sepia", "Sepia", "Colour", "A warm brown tone, like an old photograph.", {P{"amount", "Amount", 0, 1, 1, "How brown: 1 is fully sepia."}}},
        {"invert", "Invert / solarize", "Colour", "Turns colours into their opposites, or only the bright ones (solarize).",
         {P{"threshold", "Solarize above", 0, 1, 0, "0 inverts everything; higher values invert only what is brighter than this."}}},
        {"hue", "Hue rotation", "Colour", "Shifts every colour round the colour wheel, still or turning.",
         {P{"degrees", "Shift (°)", -180, 180, 90, "How far round the wheel each colour moves."},
          P{"speed", "Turn (°/s)", -360, 360, 0, "Keeps turning the colours this many degrees a second; 0 stays still."}}},
        {"adjust", "Brightness / contrast / saturation", "Colour", "The basic colour corrections.",
         {P{"brightness", "Brightness", -1, 1, 0, "Lighter or darker."}, P{"contrast", "Contrast", -1, 1, 0, "More or less difference between light and dark."},
          P{"saturation", "Saturation", -1, 1, 0, "More or less colour; -1 is grey."}, P{"gamma", "Midtones", -1, 1, 0, "Lifts or deepens the middle tones without moving black and white."}}},
        {"curves", "Colour curves", "Colour", "Shadows, midtones and highlights, and the balance of red, green and blue.",
         {P{"shadows", "Shadows", -1, 1, 0, "Lifts or crushes the dark parts."}, P{"midtones", "Midtones", -1, 1, 0, "Brightens or darkens the middle tones."},
          P{"highlights", "Highlights", -1, 1, 0, "Brightens or dims the bright parts."}, P{"red", "Red", -1, 1, 0, "More or less red in the midtones."},
          P{"green", "Green", -1, 1, 0, "More or less green in the midtones."}, P{"blue", "Blue", -1, 1, 0, "More or less blue in the midtones."}}},
        {"fill", "Colour fill", "Colour", "Covers the picture with a colour, blended in one of several ways.",
         {P{"color", "Colour", 0, 0, 0, "The colour laid over the picture.", nullptr, true, "#ff6a00"},
          P{"opacity", "Opacity", 0, 1, 0.5, "How strongly the colour covers the picture."},
          P{"blend", "Blend", 0, 4, 0, "How the colour mixes with the picture.", "Normal|Multiply|Screen|Overlay|Tint"}}},
        // Retro.
        {"crt", "CRT", "Retro", "An old tube monitor: scanlines, a curved screen, a phosphor mask and darker corners.",
         {P{"scanlines", "Scanlines", 0, 1, 0.5, "How dark the gaps between lines are."}, P{"curvature", "Curvature", 0, 1, 0.3, "How much the glass bulges."},
          P{"mask", "Phosphor mask", 0, 1, 0.4, "The red, green and blue stripes of the screen."}, P{"vignette", "Dark corners", 0, 1, 0.4, "How much the corners fade."},
          P{"flicker", "Flicker", 0, 1, 0.1, "A slight pulsing of the brightness."}}},
        {"vhs", "Old VHS", "Retro", "A worn video tape: wobbling lines, tracking bands, smeared colour and noise.",
         {P{"wobble", "Wobble", 0, 1, 0.4, "Lines drifting sideways."}, P{"noise", "Noise", 0, 1, 0.3, "Snow and specks."},
          P{"bleed", "Colour bleed", 0, 1, 0.5, "Colour smeared sideways past the edges."}, P{"tracking", "Tracking", 0, 1, 0.3, "A band of torn lines rolling up the picture."},
          P{"fade", "Faded colour", 0, 1, 0.2, "Colour washed out by age."}}},
        {"console", "Legacy console", "Retro", "Big pixels and few colours, like an old games console or handheld.",
         {P{"pixel", "Pixel size", 1, 16, 4, "How many canvas pixels each big pixel covers."}, P{"levels", "Colour levels", 2, 16, 4, "Shades per colour channel."},
          P{"dither", "Dither", 0, 1, 0.5, "A checkered pattern that blends the few colours."},
          P{"palette", "Palette", 0, 3, 0, "The colours it may use.", "Reduced colour|Green handheld|Four colour|Black and white"}}},
        {"film", "Film frame", "Retro", "Projected film: grain, scratches, a jittering frame, flicker and sprocket holes.",
         {P{"grain", "Grain", 0, 1, 0.3, "Fine moving speckle."}, P{"scratches", "Scratches", 0, 1, 0.3, "Thin lines down the film."},
          P{"jitter", "Gate weave", 0, 1, 0.3, "The frame jumping slightly up and down."}, P{"flicker", "Flicker", 0, 1, 0.3, "The light pulsing."},
          P{"sprockets", "Sprocket holes", 0, 1, 1, "The film's edge, with its holes, at the sides."}}},
        {"grain", "Film grain", "Retro", "Fine organic noise over the picture, like film stock.",
         {P{"amount", "Amount", 0, 1, 0.3, "How strong the grain is."}, P{"size", "Size", 1, 4, 1.5, "How big each speck is, in canvas pixels."},
          P{"colour", "Colour grain", 0, 1, 0, "0 grey speckle, 1 coloured speckle."}}},
        // Distort.
        {"glitch", "Glitch & distort", "Distort", "Blocks of the picture jumping sideways, with split colours.",
         {P{"amount", "Amount", 0, 1, 0.5, "How much of the picture breaks up."}, P{"block", "Block size", 0.01, 0.3, 0.08, "How tall each torn band is, as a part of the picture."},
          P{"speed", "Speed", 0, 20, 6, "Changes a second."}, P{"split", "Colour split", 0, 1, 0.5, "Red and blue pulled apart."}}},
        {"artifacts", "Digital artifacting", "Distort", "Broken video compression: blocks frozen, smeared or out of place.",
         {P{"amount", "Amount", 0, 1, 0.4, "How many blocks break."}, P{"block", "Block size", 4, 64, 16, "Block size in canvas pixels."},
          P{"speed", "Speed", 0, 20, 4, "Changes a second."}}},
        {"chromatic", "Chromatic aberration", "Distort", "Red and blue edges, like a cheap lens.",
         {P{"amount", "Amount", 0, 1, 0.3, "How far the colours separate."}, P{"edges", "Only at the edges", 0, 1, 1, "1 grows towards the edges, 0 is the same everywhere."}}},
        {"channels", "Colour channel shift", "Distort", "Moves the red, green and blue parts of the picture apart.",
         {P{"redX", "Red across", -1, 1, 0.3, "Red moves left or right."}, P{"redY", "Red down", -1, 1, 0, "Red moves up or down."},
          P{"greenX", "Green across", -1, 1, 0, "Green moves left or right."}, P{"greenY", "Green down", -1, 1, 0, "Green moves up or down."},
          P{"blueX", "Blue across", -1, 1, -0.3, "Blue moves left or right."}, P{"blueY", "Blue down", -1, 1, 0, "Blue moves up or down."}}},
        {"shake", "Screen shake", "Distort", "The whole picture shaking, as from an impact or a handheld camera.",
         {P{"amount", "Amount", 0, 1, 0.3, "How far it moves."}, P{"speed", "Speed", 0, 30, 12, "How fast it shakes."},
          P{"rotation", "Rotation", 0, 1, 0.3, "How much it also tilts."}}},
        {"wave", "Wave / ripple", "Distort", "Waves running through the picture, or rings spreading from a point.",
         {P{"mode", "Kind", 0, 1, 0, "Waves across the picture, or rings from a point.", "Wave|Ripple"},
          P{"amplitude", "Strength", 0, 1, 0.3, "How far the picture bends."}, P{"frequency", "Waves", 1, 40, 8, "How many waves fit across."},
          P{"speed", "Speed", -10, 10, 2, "How fast they travel."}, P{"x", "Centre across", 0, 1, 0.5, "Where ripples start, left to right."},
          P{"y", "Centre down", 0, 1, 0.5, "Where ripples start, top to bottom."}}},
        {"funhouse", "Funhouse mirror", "Distort", "A curved mirror: a bulge, a pinch or a wavy stretch.",
         {P{"mode", "Kind", 0, 1, 0, "Bulge or pinch at a point, or a wavy mirror.", "Bulge / pinch|Wavy mirror"},
          P{"amount", "Amount", -1, 1, 0.5, "Positive bulges, negative pinches."}, P{"x", "Centre across", 0, 1, 0.5, "Left to right."},
          P{"y", "Centre down", 0, 1, 0.5, "Top to bottom."}, P{"radius", "Size", 0.05, 1, 0.4, "How much of the picture it bends."}}},
        {"displace", "Heightmap distortion", "Distort", "Bends the picture along a moving relief, like heat haze or water.",
         {P{"amount", "Amount", 0, 1, 0.3, "How far the picture bends."}, P{"scale", "Detail", 1, 20, 4, "How fine the relief is."},
          P{"speed", "Speed", 0, 5, 0.5, "How fast it moves."}}},
        {"rain", "Rain on windshield", "Distort", "Water drops on glass in front of the picture, each bending what is behind it.",
         {P{"amount", "Drops", 0, 1, 0.5, "How many drops."}, P{"size", "Size", 0, 1, 0.5, "How big they are."},
          P{"speed", "Sliding", 0, 1, 0.3, "How fast drops slide down."}, P{"blur", "Misted glass", 0, 1, 0.4, "How blurred the picture is between drops."}}},
        // Blur.
        {"blur", "Gaussian blur", "Blur", "A smooth, even blur.", {P{"radius", "Radius", 0, 64, 8, "How far it spreads, in canvas pixels."}}},
        {"radialblur", "Radial / zoom blur", "Blur", "Blur streaking out from a point, or spinning round it.",
         {P{"mode", "Kind", 0, 1, 0, "Out from the point, or round it.", "Zoom|Spin"}, P{"amount", "Amount", 0, 1, 0.3, "How long the streaks are."},
          P{"x", "Centre across", 0, 1, 0.5, "Left to right."}, P{"y", "Centre down", 0, 1, 0.5, "Top to bottom."}}},
        {"motionblur", "Motion blur", "Blur", "Streaks in one direction, as if the picture moved fast.",
         {P{"length", "Length", 0, 200, 30, "How long the streaks are, in canvas pixels."}, P{"angle", "Angle (°)", 0, 360, 0, "Their direction: 0 is across."}}},
        {"bokeh", "Bokeh / lens blur", "Blur", "An out-of-focus lens: bright points turn into soft discs.",
         {P{"radius", "Radius", 0, 48, 12, "How far out of focus, in canvas pixels."}, P{"highlights", "Bright discs", 0, 4, 1.5, "How strongly bright points bloom."}}},
        {"dof", "Depth of field (tilt-shift)", "Blur", "A sharp band with the rest out of focus, like a miniature. There is no depth "
                                                    "in a flat video, so the band is set by hand.",
         {P{"focus", "Sharp band at", 0, 1, 0.5, "Where the sharp band sits, top to bottom."}, P{"band", "Band height", 0, 1, 0.2, "How tall the sharp band is."},
          P{"radius", "Blur", 0, 32, 12, "How out of focus the rest is, in canvas pixels."}, P{"angle", "Angle (°)", -90, 90, 0, "Tilts the band."}}},
        // Light.
        {"glow", "Glow / halation", "Light", "A soft glow round bright highlights, warmer for film halation.",
         {P{"threshold", "From brightness", 0, 1, 0.7, "Only parts brighter than this glow."}, P{"radius", "Spread", 1, 64, 16, "How far the glow spreads, in canvas pixels."},
          P{"strength", "Strength", 0, 3, 1, "How bright the glow is."}, P{"warmth", "Warmth", 0, 1, 0.3, "Tints the glow red-orange, as film halation does."}}},
        {"flare", "Lens flare / light leaks", "Light", "A lens flare from a light source, or soft washes of warm light drifting over the picture.",
         {P{"mode", "Kind", 0, 1, 0, "A flare from a point, or drifting light leaks.", "Lens flare|Light leaks"},
          P{"x", "Light across", 0, 1, 0.25, "Where the light is, left to right."}, P{"y", "Light down", 0, 1, 0.25, "Where the light is, top to bottom."},
          P{"strength", "Strength", 0, 2, 1, "How bright."}, P{"speed", "Drift", 0, 2, 0.2, "How fast light leaks move."},
          P{"color", "Colour", 0, 0, 0, "The light's colour.", nullptr, true, "#ffb060"}}},
        {"vignette", "Vignette", "Light", "Darkens or blurs the edges of the picture, as an ellipse, a circle or a border.",
         {P{"shape", "Shape", 0, 2, 0, "The shape left clear.", "Ellipse|Circle|Border"}, P{"size", "Clear area", 0, 1, 0.6, "How much of the middle stays untouched."},
          P{"softness", "Softness", 0, 1, 0.5, "How gradual the edge is."}, P{"darkness", "Darkness", 0, 1, 0.7, "How dark the edges get."},
          P{"blur", "Edge blur", 0, 1, 0, "Blurs the edges as well (or instead, with darkness 0)."}}},
        // Stylize.
        {"toon", "Cel / toon shading", "Stylize", "Flat bands of colour with dark outlines, like a cartoon.",
         {P{"levels", "Colour bands", 2, 10, 4, "How many shades each colour keeps."}, P{"edges", "Outlines", 0, 1, 0.7, "How dark the outlines are."},
          P{"threshold", "Outline detail", 0, 1, 0.3, "Lower values outline finer detail."}}},
        {"edges", "Edge detection / outline", "Stylize", "Finds the edges in the picture and draws them.",
         {P{"strength", "Strength", 0, 4, 1, "How strongly edges show."},
          P{"mode", "Style", 0, 2, 0, "Lines over the picture, glowing edges on black, or a pencil sketch.", "Outline|Neon|Sketch"},
          P{"color", "Line colour", 0, 0, 0, "The colour of the lines (outline and neon).", nullptr, true, "#000000"}}},
        {"halftone", "Halftone / dithering", "Stylize", "Print dots, or an ordered dither of few colours.",
         {P{"mode", "Kind", 0, 1, 0, "Halftone dots, or an ordered dither.", "Halftone dots|Dither"},
          P{"size", "Size", 2, 32, 8, "The dot spacing or dither cell, in canvas pixels."}, P{"angle", "Angle (°)", 0, 90, 45, "The dot screen's angle."},
          P{"colour", "In colour", 0, 1, 1, "1 keeps the colours, 0 black on white."}}},
        {"bezel", "Bezel / frame", "Stylize", "A frame round the picture: a monitor, a TV, a phone or rounded corners. For your own frame "
                                            "picture, put a PNG with a see-through middle on a track above.",
         {P{"style", "Style", 0, 3, 0, "The kind of frame.", "Monitor|Television|Phone|Rounded corners"},
          P{"thickness", "Thickness", 0, 1, 0.3, "How wide the frame is."}, P{"color", "Colour", 0, 0, 0, "The frame's colour.", nullptr, true, "#1c1c20"}}},
        // Particles: drawn from the time alone, so scrubbing and the export agree.
        {"dust", "Dust motes", "Particles", "Floating specks of dust catching the light, for sunlit rooms and moody interviews.",
         particleParams({0.4, 8, 12, 300, 0.6, 0.7, 2, 0.7, 0.2, 0.5, 0, 1, "#fff2d0"})},
        {"bokehorbs", "Bokeh orbs", "Particles", "Soft, out-of-focus discs of light drifting across the frame.",
         particleParams({0.45, 50, 15, 200, 0.4, 0.8, 1, 0.4, 0.6, 0.2, 0, 1, "#ffd08a"})},
        {"rainfall", "Rain", "Particles", "Falling streaks of rain, from drizzle to a downpour.",
         particleParams({0.5, 3, 900, 100, 0.05, 0.6, 2, 0.45, 0.1, 0, 0, 1, "#cfe3ff"})},
        {"snowfall", "Snow", "Particles", "Drifting snowflakes, from light flurries to a blizzard.",
         particleParams({0.45, 10, 70, 95, 0.8, 0.8, 2, 0.9, 0, 0, 0.5, 0, "#ffffff"})},
        {"sparks", "Sparks & embers", "Particles", "Glowing orange sparks rising and burning out.",
         particleParams({0.3, 5, 160, 265, 0.5, 0.6, 2, 1, 0.4, 0, 0, 2, "#ff7a1a"})},
        {"ash", "Falling ash", "Particles", "Grey flakes of ash drifting down after a fire.",
         particleParams({0.4, 9, 30, 100, 0.9, 0.6, 2, 0.8, 0.3, 0, 0.3, 0, "#9a9590"})},
        {"confetti", "Confetti", "Particles", "Bright paper confetti tumbling down.",
         particleParams({0.5, 12, 140, 95, 0.7, 0.5, 2, 1, 1, 0, 1, 0, "#ffffff"})},
        {"bubbles", "Bubbles", "Particles", "Bubbles rising, as under water or from a drink.",
         particleParams({0.3, 25, 60, 270, 0.6, 0.6, 1, 0.6, 0.2, 0, 0, 1, "#cfefff"})},
        {"fireflies", "Fireflies", "Particles", "Little lights wandering and blinking, for dusk and fairy-tale scenes.",
         particleParams({0.3, 16, 8, 0, 1, 0.5, 1, 1, 0.2, 0, 0, 2, "#d8ff6a"})},
        {"starfield", "Starfield", "Particles", "Twinkling stars, still or drifting past.",
         particleParams({0.35, 14, 0, 180, 0, 0.5, 1, 1, 0.3, 0.8, 0, 1, "#ffffff"})},
        {"smoke", "Smoke", "Particles", "Wisps of smoke curling up.",
         {P{"amount", "Amount", 0, 1, 0.5, "How thick the smoke is."}, P{"scale", "Size", 0.5, 8, 2.5, "Smaller numbers make bigger billows."},
          P{"speed", "Speed", 0, 1, 0.15, "How fast it moves."}, P{"direction", "Direction (°)", 0, 360, 270, "Where it drifts: 270 is up."},
          P{"height", "Spread", 0, 1, 0.3, "0 gathers it at the bottom, 1 fills the whole picture."},
          P{"detail", "Curl", 0, 1, 0.5, "How much it swirls."}, P{"color", "Colour", 0, 0, 0, "Its colour.", nullptr, true, "#b4b4b4"},
          P{"opacity", "Opacity", 0, 1, 0.7, "How strongly it shows."},
          P{"blend", "Blend", 0, 2, 0, "How it mixes with the picture.", "Normal|Screen|Add"}}},
        {"fog", "Fog & mist", "Particles", "Low, slow fog that softens what is behind it.",
         {P{"amount", "Amount", 0, 1, 0.6, "How thick the fog is."}, P{"scale", "Size", 0.5, 8, 1.5, "Smaller numbers make bigger banks."},
          P{"speed", "Speed", 0, 1, 0.05, "How fast it drifts."}, P{"direction", "Direction (°)", 0, 360, 0, "Where it drifts: 0 is right."},
          P{"height", "Spread", 0, 1, 0.2, "0 keeps it low, 1 fills the whole picture."},
          P{"detail", "Swirl", 0, 1, 0.4, "How much it swirls."}, P{"color", "Colour", 0, 0, 0, "Its colour.", nullptr, true, "#dfe6ee"},
          P{"opacity", "Opacity", 0, 1, 0.8, "How strongly it shows."},
          P{"blend", "Blend", 0, 2, 0, "How it mixes with the picture.", "Normal|Screen|Add"}}},
        {"datastream", "Data streams", "Particles", "Columns of glowing characters streaming down, for tech and sci-fi.",
         {P{"amount", "Amount", 0, 1, 0.5, "How many columns stream."}, P{"size", "Size", 6, 80, 18, "Character height, in canvas pixels."},
          P{"speed", "Speed", 0, 1500, 300, "How fast they fall, in canvas pixels a second."}, P{"trail", "Trail", 0, 1, 0.5, "How long each stream is."},
          P{"color", "Colour", 0, 0, 0, "Their colour.", nullptr, true, "#35ff7a"}, P{"opacity", "Opacity", 0, 1, 0.9, "How strongly they show."},
          P{"head", "Bright heads", 0, 1, 1, "How white the leading character is."},
          P{"blend", "Blend", 0, 2, 2, "How they mix with the picture.", "Normal|Screen|Add"}}},
        {"glitchblocks", "Glitch blocks", "Particles", "Bars and blocks of colour flashing over the picture.",
         {P{"amount", "Amount", 0, 1, 0.4, "How many blocks."}, P{"size", "Size", 4, 120, 30, "Block size, in canvas pixels."},
          P{"speed", "Speed", 0.5, 30, 8, "Changes a second."}, P{"color", "Colour", 0, 0, 0, "Their main colour.", nullptr, true, "#ffffff"},
          P{"opacity", "Opacity", 0, 1, 0.6, "How strongly they show."}, P{"variety", "Colour variety", 0, 1, 0.8, "How many get a vivid colour instead."},
          P{"blend", "Blend", 0, 2, 0, "How they mix with the picture.", "Normal|Screen|Add"}}},
        // Key.
        {"chromakey", "Chroma key", "Key", "Makes one colour see-through (a green or blue screen). Best on a single layer.",
         {P{"color", "Key colour", 0, 0, 0, "The backdrop colour to take out.", nullptr, true, "#00ff00"},
          P{"tolerance", "Tolerance", 0, 1, 0.3, "How far from the key colour still goes."}, P{"softness", "Softness", 0, 1, 0.1, "How soft the edge is."},
          P{"spill", "Spill removal", 0, 1, 0.5, "Takes the backdrop's tint off edges and hair."}}},
        // Custom.
        {"shader", "Your own shader", "Custom", "A filter you write yourself, in GLSL like a ShaderToy image shader: paste one in, "
                                                 "change it while the preview runs, and keep it as a preset for other projects.",
         {P{"code", "Code", 0, 0, 0, "The shader: a mainImage function, as on ShaderToy.", nullptr, false, "#ffffff", true, kDefaultUserShader},
          P{"image", "Picture", 0, 0, 0, "A picture the shader can read as iChannel1 (a texture, a height map).", nullptr, false, "#ffffff", true, ""},
          P{"p1", "Setting 1", 0, 1, 0.5, "iParams.x in the shader."}, P{"p2", "Setting 2", 0, 1, 0.5, "iParams.y in the shader."},
          P{"p3", "Setting 3", 0, 1, 0.5, "iParams.z in the shader."}, P{"p4", "Setting 4", 0, 1, 0.5, "iParams.w in the shader."},
          P{"color", "Colour", 0, 0, 0, "iColor in the shader.", nullptr, true, "#ffffff"}}},
        {"decolor", "Decolor", "Colour", "Takes colour out the way a worn medium does: plainly, or as a VHS tape would, with washed, "
                                         "bleeding colour, soft detail, lifted blacks and a little noise.",
         {P{"amount", "Amount", 0, 1, 0.7, "How much colour goes."},
          P{"style", "Style", 0, 1, 1, "Plain takes the colour out evenly; VHS fades it the way tape does.", "Plain|VHS"},
          P{"bleed", "Colour bleed", 0, 1, 0.5, "How far colour smears to the right of edges (VHS)."},
          P{"soft", "Softness", 0, 1, 0.4, "How much fine detail is lost (VHS)."},
          P{"noise", "Noise", 0, 1, 0.25, "Tape noise and faint lines (VHS)."}}},
        // Not offered in the filter menus: the effect over a cut that a transition from the Modifiers palette adds.
        {"transition", "Transition effect", "Transition", "The effect a transition plays over a cut: a shader that builds up to the "
                                                        "cut and falls away after it.",
         {P{"code", "Code", 0, 0, 0, "The shader: a mainImage function; iTime is seconds in, iParams.w the length.", nullptr, false, "#ffffff", true, ""},
          P{"duration", "Length (s)", 0.05, 10, 1, "How long the transition is: the effect peaks halfway."},
          P{"p1", "Setting 1", 0, 1, 0.5, "iParams.x in the shader."}, P{"p2", "Setting 2", 0, 1, 0.5, "iParams.y in the shader."},
          P{"p3", "Setting 3", 0, 1, 0.5, "iParams.z in the shader."}}},
        {"heightmap", "Picture heightmap", "Distort", "A picture you choose, read as a relief (light is high, dark is low): it bends the "
                                                      "picture like textured glass and catches a glare.",
         {P{"image", "Height map", 0, 0, 0, "A greyscale picture: light parts stand up, dark parts sink.", nullptr, false, "#ffffff", true, ""},
          P{"amount", "Refraction", 0, 1, 0.4, "How far the relief bends the picture."},
          P{"glare", "Glare", 0, 1, 0.6, "How bright the light catching the relief is."},
          P{"shine", "Shininess", 0, 1, 0.5, "Broad soft glare, or small sharp glints."},
          P{"angle", "Light from (°)", 0, 360, 135, "Where the light comes from."},
          P{"tile", "Repeat", 0.25, 8, 1, "How many times the picture repeats across."},
          P{"color", "Glare colour", 0, 0, 0, "The light's colour.", nullptr, true, "#ffffff"}}},
        {"depthblur", "Depth of field (depth map)", "Blur", "True depth of field from a depth map you choose (light near, dark far, "
                                                           "as depth tools make them): points away from the focus blur by how far they are.",
         {P{"image", "Depth map", 0, 0, 0, "A greyscale depth picture of the shot, the same shape as the frame.", nullptr, false, "#ffffff", true, ""},
          P{"focus", "Focus", 0, 1, 0.8, "The depth that stays sharp: 1 is the nearest, 0 the farthest."},
          P{"band", "In focus", 0, 1, 0.15, "How deep the sharp zone is."},
          P{"radius", "Blur", 0, 64, 16, "The most blur, in canvas pixels."},
          P{"highlights", "Bokeh highlights", 0, 1, 0.4, "How strongly bright points bloom into discs."},
          P{"invert", "Depth map", 0, 1, 0, "Which way the depth map runs.", "Light is near|Light is far"}}},
        // Face: these follow the faces that Find faces found in the video under them.
        {"faceblur", "Face blur", "Face", "Hides faces: pixelates or blurs each face found (use Find faces first).",
         {P{"mode", "Kind", 0, 1, 0, "Big pixels, or a blur.", "Pixelate|Blur"},
          P{"size", "Strength", 0, 1, 0.4, "How big the pixels are, or how strong the blur."},
          P{"padding", "Margin", 0, 1, 0.2, "How far past the face it reaches."}}},
        {"eyes", "Eye replacement", "Face", "Puts a picture on each eye, turned with the face; without a picture, googly eyes "
                                             "(use Find faces first).",
         {P{"image", "Eye picture", 0, 0, 0, "A picture (PNG with see-through parts works best) drawn on each eye.", nullptr, false, "#ffffff", true, ""},
          P{"size", "Size", 0, 1, 0.5, "How big, against the distance between the eyes."},
          P{"wobble", "Wobble", 0, 1, 0.5, "How much googly pupils roll about."}}},
        {"bigeyes", "Big eyes", "Face", "Swells the eyes, cartoon style (use Find faces first).",
         {P{"amount", "Amount", 0, 1, 0.6, "How much bigger."}}},
        {"lips", "Lip colour", "Face", "Recolours the lips, like lipstick (use Find faces first).",
         {P{"color", "Colour", 0, 0, 0, "The lips' new colour.", nullptr, true, "#c2185b"},
          P{"strength", "Strength", 0, 1, 0.6, "How strongly."},
          P{"selective", "Only the lips", 0, 1, 0.7, "How much it keeps to red parts, leaving skin and teeth alone."},
          P{"height", "Mouth height", 0, 1, 0.4, "How open the mouth area is."}}},
    };
    return types;
}

inline const FilterType* findFilterType(const std::string& type)
{
    for (const auto& t : filterTypes())
        if (type == t.type) return &t;
    return nullptr;
}

inline const char* const kFilterScopes[] = {"below", "above", "layer", "frame"};

// A #rrggbb as 0..1 red, green and blue (black when malformed).
inline std::array<float, 3> filterColor(const std::string& hex)
{
    std::array<float, 3> rgb{0, 0, 0};
    if (hex.size() != 7 || hex[0] != '#') return rgb;
    for (int i = 0; i < 3; ++i) {
        try {
            rgb[static_cast<std::size_t>(i)] = static_cast<float>(std::stoi(hex.substr(static_cast<std::size_t>(1 + 2 * i), 2), nullptr, 16)) / 255.0f;
        } catch (...) {
            return {0, 0, 0};
        }
    }
    return rgb;
}

// A filter's value for `p`: the one given, kept in range, else the default.
inline double filterValue(const Json& filter, const FilterParam& p)
{
    if (!filter.is_object() || !filter.contains(p.name) || !filter[p.name].is_number()) return p.def;
    double v = std::clamp(filter[p.name].get<double>(), p.min, p.max);
    if (p.choices != nullptr) v = std::round(v);
    return v;
}

inline std::string filterTextValue(const Json& filter, const FilterParam& p)
{
    if (filter.is_object() && filter.contains(p.name) && filter[p.name].is_string()) {
        std::string s = filter[p.name].get<std::string>();
        if (s.size() > kMaxFilterText) s.resize(kMaxFilterText);
        return s;
    }
    return p.textDef;
}

inline std::string filterColorValue(const Json& filter, const FilterParam& p)
{
    if (filter.is_object() && filter.contains(p.name) && filter[p.name].is_string()) {
        const std::string s = filter[p.name].get<std::string>();
        if (s.size() == 7 && s[0] == '#' && s.find_first_not_of("0123456789abcdefABCDEF", 1) == std::string::npos) return s;
    }
    return p.colorDef;
}

// `given` checked and completed: the type must be known, unknown params and wrong types are refused, numbers
// are kept in range and every param gets its value. Throws std::invalid_argument.
inline Json normalizeFilter(const Json& given)
{
    if (!given.is_object() || !given.contains("type") || !given["type"].is_string()) throw std::invalid_argument("a filter needs a \"type\"");
    const std::string type = given["type"].get<std::string>();
    const FilterType* t = findFilterType(type);
    if (t == nullptr) throw std::invalid_argument("no filter called \"" + type + "\"");
    Json out = {{"type", type}};
    for (const auto& [name, value] : given.items()) {
        if (name == "type") continue;
        if (name == "mix") {
            if (!value.is_number()) throw std::invalid_argument("mix is a number from 0 to 1");
            continue;
        }
        const auto p = std::find_if(t->params.begin(), t->params.end(), [&](const FilterParam& q) { return name == q.name; });
        if (p == t->params.end()) throw std::invalid_argument(std::string("a ") + type + " filter has no \"" + name + "\"");
        if (p->text) {
            if (!value.is_string()) throw std::invalid_argument(name + " is text");
            if (value.get<std::string>().size() > kMaxFilterText) throw std::invalid_argument(name + " is longer than 64 KB");
            continue;
        }
        if (p->color ? !value.is_string() : !value.is_number()) throw std::invalid_argument(name + (p->color ? " is a #rrggbb colour" : " is a number"));
    }
    for (const auto& p : t->params) {
        if (p.text) out[p.name] = filterTextValue(given, p);
        else if (p.color) out[p.name] = filterColorValue(given, p);
        else out[p.name] = filterValue(given, p);
    }
    out["mix"] = std::clamp(given.value("mix", 1.0), 0.0, 1.0);
    return out;
}

// Ready-made looks: a name, what it is for, the scope it suits and its filters (filter.add takes one by name).
inline const Json& filterPresets()
{
    static const Json presets = Json::parse(R"([
      {"name":"Retro TV","tip":"An old tube television: curved glass, scanlines and slightly split colour.","scope":"frame",
       "filters":[{"type":"crt"},{"type":"chromatic","amount":0.15}]},
      {"name":"Worn VHS tape","tip":"A home video played one time too many.","scope":"frame",
       "filters":[{"type":"vhs","wobble":0.5,"noise":0.35,"tracking":0.4},{"type":"chromatic","amount":0.2,"edges":0}]},
      {"name":"Old film","tip":"Warm, scratched, flickering film with sprocket holes.","scope":"frame",
       "filters":[{"type":"sepia","amount":0.7},{"type":"film"},{"type":"vignette","darkness":0.6}]},
      {"name":"Silent movie","tip":"Black and white, heavy grain and scratches, dark corners.","scope":"frame",
       "filters":[{"type":"grayscale"},{"type":"adjust","contrast":0.25},{"type":"film","grain":0.5,"scratches":0.5,"flicker":0.5,"sprockets":0},{"type":"vignette","darkness":0.8}]},
      {"name":"Film noir","tip":"Hard black and white with deep shadows.","scope":"below",
       "filters":[{"type":"grayscale"},{"type":"adjust","contrast":0.45,"brightness":-0.05},{"type":"grain","amount":0.2},{"type":"vignette","darkness":0.8,"size":0.5}]},
      {"name":"Dreamy glow","tip":"Soft, bright and a little faded, with glowing highlights.","scope":"below",
       "filters":[{"type":"glow","threshold":0.55,"radius":24,"strength":1.2,"warmth":0.2},{"type":"adjust","saturation":-0.15,"brightness":0.05},{"type":"vignette","darkness":0.3}]},
      {"name":"Teal and orange","tip":"The blockbuster grade: warm skin, cool shadows.","scope":"below",
       "filters":[{"type":"curves","shadows":0.05,"highlights":0.1,"red":0.2,"blue":0.15,"green":-0.05},{"type":"adjust","contrast":0.15,"saturation":0.15},{"type":"vignette","darkness":0.4}]},
      {"name":"Cyberpunk glitch","tip":"Torn, colour-split digital breakup with glowing edges.","scope":"frame",
       "filters":[{"type":"glitch","amount":0.4},{"type":"chromatic","amount":0.4},{"type":"glow","threshold":0.6,"strength":0.8}]},
      {"name":"Corrupted video","tip":"Broken compression blocks and smeared colour.","scope":"frame",
       "filters":[{"type":"artifacts","amount":0.5},{"type":"channels","redX":0.15,"blueX":-0.15}]},
      {"name":"8-bit console","tip":"Big pixels and a few colours, like an old games console.","scope":"frame",
       "filters":[{"type":"console","pixel":6,"levels":4}]},
      {"name":"Green handheld","tip":"Four shades of green, like an early handheld.","scope":"frame",
       "filters":[{"type":"console","pixel":5,"palette":1}]},
      {"name":"Comic book","tip":"Flat colour, ink outlines and print dots.","scope":"below",
       "filters":[{"type":"toon","levels":5},{"type":"halftone","size":6,"mix":0.35}]},
      {"name":"Pencil sketch","tip":"Grey pencil lines on paper.","scope":"below",
       "filters":[{"type":"edges","mode":2,"strength":2}]},
      {"name":"Neon edges","tip":"Glowing outlines on black.","scope":"below",
       "filters":[{"type":"edges","mode":1,"strength":2.5},{"type":"glow","threshold":0.3,"strength":1.5}]},
      {"name":"Underwater","tip":"Wavering blue-green water.","scope":"below",
       "filters":[{"type":"displace","amount":0.25,"scale":3,"speed":0.4},{"type":"fill","color":"#1a9ec8","opacity":0.35,"blend":1},{"type":"blur","radius":2}]},
      {"name":"Heat haze","tip":"Shimmering air, as over a hot road.","scope":"below",
       "filters":[{"type":"displace","amount":0.12,"scale":9,"speed":1.5}]},
      {"name":"Earthquake","tip":"A violent shake with motion blur.","scope":"frame",
       "filters":[{"type":"shake","amount":0.7,"speed":18},{"type":"motionblur","length":14,"angle":90}]},
      {"name":"Impact","tip":"A short, sharp jolt: use on a clip a few frames long.","scope":"frame",
       "filters":[{"type":"shake","amount":1,"speed":30,"rotation":0.6},{"type":"radialblur","amount":0.25},{"type":"adjust","brightness":0.15}]},
      {"name":"Miniature world","tip":"Tilt-shift: a sharp band and bright colour, like a model.","scope":"below",
       "filters":[{"type":"dof","band":0.25,"radius":14},{"type":"adjust","saturation":0.35,"contrast":0.15}]},
      {"name":"Security camera","tip":"Grainy, washed-out surveillance footage.","scope":"frame",
       "filters":[{"type":"grayscale","amount":0.85},{"type":"vhs","wobble":0.1,"noise":0.45,"bleed":0.2,"tracking":0.1},{"type":"vignette","darkness":0.5},{"type":"fill","color":"#7aff9c","opacity":0.12,"blend":1}]},
      {"name":"Rainy window","tip":"Watching through a wet, misted window.","scope":"frame",
       "filters":[{"type":"rain"},{"type":"adjust","saturation":-0.3,"brightness":-0.05},{"type":"fill","color":"#7fa6d6","opacity":0.15,"blend":1}]},
      {"name":"Summer light leaks","tip":"Warm washes of light drifting over the picture.","scope":"frame",
       "filters":[{"type":"flare","mode":1,"strength":0.9},{"type":"adjust","brightness":0.04,"saturation":0.1}]},
      {"name":"Sun flare","tip":"A lens flare from the top left.","scope":"frame",
       "filters":[{"type":"flare"},{"type":"glow","threshold":0.8,"strength":0.6,"warmth":0.4}]},
      {"name":"Out of focus","tip":"A soft lens blur with round highlights.","scope":"below",
       "filters":[{"type":"bokeh","radius":16}]},
      {"name":"Hallucination","tip":"Colours turning and the picture swimming.","scope":"below",
       "filters":[{"type":"hue","degrees":0,"speed":90},{"type":"wave","amplitude":0.4,"frequency":4,"speed":1}]},
      {"name":"Funhouse","tip":"A wavy carnival mirror.","scope":"below",
       "filters":[{"type":"funhouse","mode":1,"amount":0.6}]},
      {"name":"Green screen","tip":"Takes out a green backdrop from the video track under it.","scope":"layer",
       "filters":[{"type":"chromakey"}]},
      {"name":"Monitor frame","tip":"The picture inside a dark monitor bezel.","scope":"frame",
       "filters":[{"type":"bezel","style":0,"thickness":0.4}]},
      {"name":"Sunlit dust","group":"Particles","tip":"Dust motes floating in warm light.","scope":"below",
       "filters":[{"type":"dust"},{"type":"flare","mode":1,"strength":0.5,"speed":0.1}]},
      {"name":"Dreamy bokeh","group":"Particles","tip":"Big soft orbs of light drifting past.","scope":"below",
       "filters":[{"type":"bokehorbs"},{"type":"bokehorbs","size":25,"amount":0.4,"opacity":0.25,"color":"#ffeac2","speed":8}]},
      {"name":"Film grain","group":"Particles","tip":"Fine organic grain that takes the digital edge off.","scope":"frame",
       "filters":[{"type":"grain","amount":0.35}]},
      {"name":"Light leaks","group":"Particles","tip":"Warm washes of light drifting over the picture.","scope":"frame",
       "filters":[{"type":"flare","mode":1,"strength":1,"speed":0.3}]},
      {"name":"Drizzle","group":"Particles","tip":"Light, fine rain.","scope":"below",
       "filters":[{"type":"rainfall","amount":0.3,"speed":600,"opacity":0.3}]},
      {"name":"Downpour","group":"Particles","tip":"Heavy rain in the dark, with spray.","scope":"below",
       "filters":[{"type":"adjust","brightness":-0.12,"saturation":-0.3},{"type":"rainfall","amount":0.95,"speed":1300,"opacity":0.55},{"type":"fog","amount":0.35,"height":0.6,"opacity":0.4}]},
      {"name":"Light snow","group":"Particles","tip":"A few flakes drifting down.","scope":"below",
       "filters":[{"type":"snowfall","amount":0.3,"speed":45}]},
      {"name":"Blizzard","group":"Particles","tip":"Driving snow and white-out fog.","scope":"below",
       "filters":[{"type":"snowfall","amount":0.95,"speed":260,"direction":125,"wander":1,"layers":2},{"type":"fog","amount":0.5,"height":0.8,"speed":0.3,"opacity":0.6}]},
      {"name":"Morning mist","group":"Particles","tip":"Low mist that sets the subject apart from the background.","scope":"below",
       "filters":[{"type":"fog"}]},
      {"name":"Campfire embers","group":"Particles","tip":"Embers rising and glowing.","scope":"below",
       "filters":[{"type":"sparks","amount":0.25,"speed":110,"wander":0.8},{"type":"glow","threshold":0.75,"strength":0.8,"warmth":0.6}]},
      {"name":"Welding sparks","group":"Particles","tip":"Fast, bright sparks flying sideways.","scope":"below",
       "filters":[{"type":"sparks","amount":0.6,"speed":700,"direction":20,"size":3,"color":"#ffd36b"}]},
      {"name":"Smoky room","group":"Particles","tip":"Smoke hanging and curling in the air.","scope":"below",
       "filters":[{"type":"smoke","height":0.8,"opacity":0.45,"speed":0.08}]},
      {"name":"Aftermath","group":"Particles","tip":"Ash falling through smoke, colour drained.","scope":"below",
       "filters":[{"type":"grayscale","amount":0.5},{"type":"smoke","color":"#6e6a66","opacity":0.5},{"type":"ash"}]},
      {"name":"Data streams","group":"Particles","tip":"Green characters streaming down the screen.","scope":"below",
       "filters":[{"type":"datastream"}]},
      {"name":"Digital glitch","group":"Particles","tip":"Flashing blocks and torn picture.","scope":"frame",
       "filters":[{"type":"glitchblocks"},{"type":"glitch","amount":0.3}]},
      {"name":"Party confetti","group":"Particles","tip":"Confetti falling for a celebration.","scope":"below",
       "filters":[{"type":"confetti"}]},
      {"name":"Bubbles","group":"Particles","tip":"Bubbles rising through water.","scope":"below",
       "filters":[{"type":"displace","amount":0.12,"scale":3,"speed":0.4},{"type":"bubbles"}]},
      {"name":"Fireflies at dusk","group":"Particles","tip":"Blinking fireflies on a darkened picture.","scope":"below",
       "filters":[{"type":"adjust","brightness":-0.25,"saturation":-0.2},{"type":"fireflies"}]},
      {"name":"Starry night","group":"Particles","tip":"Twinkling stars over the picture.","scope":"below",
       "filters":[{"type":"starfield"}]},
      {"name":"Decolor: VHS","tip":"Washed, bleeding tape colour with soft detail and a little noise.","scope":"frame",
       "filters":[{"type":"decolor","amount":0.7,"style":1,"bleed":0.6,"soft":0.5,"noise":0.3}]},
      {"name":"Fade in from black","group":"Fades","tip":"The whole picture comes up out of black.","scope":"frame",
       "duration":1.5,"fadeIn":0,"fadeOut":1.5,"filters":[{"type":"fill","color":"#000000","opacity":1,"blend":0}]},
      {"name":"Fade out to black","group":"Fades","tip":"The whole picture goes down to black.","scope":"frame",
       "duration":1.5,"fadeIn":1.5,"fadeOut":0,"filters":[{"type":"fill","color":"#000000","opacity":1,"blend":0}]},
      {"name":"Dip to black","group":"Fades","tip":"Down to black and back up: a soft cut between two scenes.","scope":"frame",
       "duration":1,"fade":0.5,"filters":[{"type":"fill","color":"#000000","opacity":1,"blend":0}]},
      {"name":"Dip to white","group":"Fades","tip":"A flash to white and back, for a jump in time or a reveal.","scope":"frame",
       "duration":1,"fade":0.5,"filters":[{"type":"fill","color":"#ffffff","opacity":1,"blend":0}]},
      {"name":"Fade to grey","group":"Fades","tip":"The colour drains out of the whole picture.","scope":"frame",
       "duration":2,"fadeIn":2,"fadeOut":0,"filters":[{"type":"grayscale","amount":1}]}
    ])");
    return presets;
}

inline const Json* findFilterPreset(const std::string& name)
{
    for (const auto& p : filterPresets())
        if (p["name"] == name) return &p;
    return nullptr;
}

// What the timeline calls a filter clip: its name, else its filters' names ("CRT + Glow"), else "Filter".
inline std::string filterClipName(const Json& params)
{
    if (params.is_object() && params.contains("name") && params["name"].is_string() && !params["name"].get<std::string>().empty())
        return params["name"].get<std::string>();
    std::string out;
    if (params.is_object() && params.contains("filters") && params["filters"].is_array()) {
        for (const auto& f : params["filters"]) {
            const FilterType* t = findFilterType(f.value("type", std::string()));
            if (t == nullptr) continue;
            if (!out.empty()) out += " + ";
            out += t->label;
        }
    }
    return out.empty() ? "Filter" : out;
}

// Each track's kind, by index (what filter clips need to know of the project).
template <class Project>
std::vector<std::string> trackKinds(const Project& p)
{
    std::vector<std::string> out;
    for (const auto& t : p.tracks) out.push_back(t.kind);
    return out;
}

// The catalogue as JSON, for the editor and for agents (filter.types).
inline Json filterTypesJson()
{
    Json out = Json::array();
    for (const auto& t : filterTypes()) {
        Json params = Json::array();
        for (const auto& p : t.params) {
            Json pj = {{"name", p.name}, {"label", p.label}, {"tip", p.tip}};
            if (p.text) {
                pj["kind"] = std::string(p.name) == "code" ? "code" : "image";
                pj["default"] = p.textDef;
            } else if (p.color) {
                pj["kind"] = "color";
                pj["default"] = p.colorDef;
            } else if (p.choices != nullptr) {
                pj["kind"] = "choice";
                pj["default"] = p.def;
                Json names = Json::array();
                std::string s = p.choices;
                for (std::size_t at = 0;;) {
                    const std::size_t bar = s.find('|', at);
                    names.push_back(s.substr(at, bar == std::string::npos ? std::string::npos : bar - at));
                    if (bar == std::string::npos) break;
                    at = bar + 1;
                }
                pj["choices"] = names;
            } else {
                pj["kind"] = "number";
                pj["min"] = p.min;
                pj["max"] = p.max;
                pj["default"] = p.def;
            }
            params.push_back(pj);
        }
        out.push_back({{"type", t.type}, {"label", t.label}, {"group", t.group}, {"tip", t.tip}, {"params", params}});
    }
    return out;
}

} // namespace awesomecam::core
