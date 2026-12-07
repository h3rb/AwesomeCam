// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "camawesome/core/CommandBus.hpp"

#include <algorithm>
#include <array>
#include <stdexcept>
#include <cmath>
#include <string>
#include <vector>

namespace camawesome::core {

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
};

struct FilterType {
    const char* type;
    const char* label;
    const char* group; // Look, Retro, Distort, Blur, Light, Stylize, Key
    const char* tip;
    std::vector<FilterParam> params;
};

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
        // Key.
        {"chromakey", "Chroma key", "Key", "Makes one colour see-through (a green or blue screen). Best on a single layer.",
         {P{"color", "Key colour", 0, 0, 0, "The backdrop colour to take out.", nullptr, true, "#00ff00"},
          P{"tolerance", "Tolerance", 0, 1, 0.3, "How far from the key colour still goes."}, P{"softness", "Softness", 0, 1, 0.1, "How soft the edge is."},
          P{"spill", "Spill removal", 0, 1, 0.5, "Takes the backdrop's tint off edges and hair."}}},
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
        if (p->color ? !value.is_string() : !value.is_number()) throw std::invalid_argument(name + (p->color ? " is a #rrggbb colour" : " is a number"));
    }
    for (const auto& p : t->params) {
        if (p.color) out[p.name] = filterColorValue(given, p);
        else out[p.name] = filterValue(given, p);
    }
    out["mix"] = std::clamp(given.value("mix", 1.0), 0.0, 1.0);
    return out;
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
            if (p.color) {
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

} // namespace camawesome::core
