// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
// The Modifiers palette's model: the composite divider, staged media kinds, the transitions catalog,
// the decolor and transition filters, and the model and template annotations.
#include "awesomecam/core/Filters.hpp"
#include "awesomecam/core/Timeline.hpp"
#include "awesomecam/core/TransitionCatalog.hpp"
#include "awesomecam/core/Transitions.hpp"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <set>
#include <string>

using namespace awesomecam::core;

namespace {

bool refused(CommandBus& bus, const std::string& name, const Json& params)
{
    try {
        bus.execute(name, params);
    } catch (const std::exception&) {
        return true;
    }
    return false;
}

} // namespace

TEST_CASE("the composite divider keeps only filter tracks after it", "[core][modifiers]")
{
    Project p;
    CommandBus bus;
    addTimelineCommands(bus, p);
    bus.execute("track.add", {{"kind", "video"}});
    const Json divider = bus.execute("track.add", {{"kind", "composite"}});
    CHECK(divider["index"] == 1);
    CHECK(p.tracks[1].name == "Composite");
    CHECK(p.compositeIndex() == 1);
    CHECK(refused(bus, "track.add", {{"kind", "composite"}}));

    // New picture tracks go under the divider; a filter track may go over it.
    const Json overlay = bus.execute("track.add", {{"kind", "overlay"}});
    CHECK(overlay["index"] == 1);
    CHECK(p.compositeIndex() == 2);
    CHECK(refused(bus, "track.add", {{"kind", "video"}, {"at", 3}}));
    bus.execute("track.add", {{"kind", "filter"}, {"at", 3}});
    CHECK(p.tracks[3].kind == "filter");
    CHECK(refused(bus, "track.move", {{"track", p.tracks[0].id}, {"to", 3}}));

    // A finished-frame fade on that filter track.
    const Json fade = bus.execute("filter.add", {{"start", 0.0}, {"preset", "Fade out to black"}, {"track", p.tracks[3].id}});
    CHECK(fade.contains("id"));

    // Saved and opened again as it was.
    const Json saved = p.toJson();
    CHECK(Project::fromJson(saved).toJson() == saved);
}

TEST_CASE("captions, fonts and models are staged as media without a duration", "[core][modifiers]")
{
    CHECK(mediaKindForPath("C:/x/talk.SRT") == "captions");
    CHECK(mediaKindForPath("font.otf") == "font");
    CHECK(mediaKindForPath("teapot.obj") == "model");
    CHECK(mediaKindForPath("part.stl") == "model");
    CHECK(mediaKindForPath("take.mp4").empty());

    Project p;
    CommandBus bus;
    addTimelineCommands(bus, p);
    const Json font = bus.execute("media.add", {{"path", "C:/fonts/Bangers.ttf"}, {"kind", "font"}});
    CHECK(p.findMedia(font["id"].get<std::string>())->kind == "font");
    CHECK(refused(bus, "media.add", {{"path", "take.mp4"}}));
    const Json saved = p.toJson();
    CHECK(Project::fromJson(saved).toJson() == saved);
}

TEST_CASE("every catalog transition is a known type with a known effect and a sane look", "[core][modifiers]")
{
    const auto& types = transitionTypes();
    std::set<std::string> names;
    std::size_t entrances = 0;
    REQUIRE(transitionCatalog().size() >= 80);
    for (const auto& e : transitionCatalog()) {
        INFO(e.dump());
        const std::string type = e["type"].get<std::string>();
        CHECK(std::find(types.begin(), types.end(), type) != types.end());
        CHECK(names.insert(e["name"].get<std::string>()).second);
        CHECK(e["duration"].get<double>() >= 0.1);
        CHECK(e["duration"].get<double>() <= 5.0);
        if (e.contains("effect")) {
            const Json f = transitionEffectFilter(e, 1.0);
            REQUIRE(f.is_object());
            CHECK(f["code"].get<std::string>().find("mainImage") != std::string::npos);
        }
        if (e["group"] == "Entrances & exits") ++entrances;
        for (const double t : {0.0, 0.25, 0.5, 0.75, 1.0})
            for (const bool out : {false, true}) {
                const TransitionLook l = transitionLook(type, t, out);
                CHECK(std::isfinite(l.opacity));
                CHECK(std::isfinite(l.dx));
                CHECK(std::isfinite(l.dy));
                CHECK(std::isfinite(l.scale));
            }
    }
    CHECK(entrances == 8);
    // A user's own effect gets the shared helpers in front of its code.
    const Json own = transitionEffectFilter(Json{{"code", "void mainImage(out vec4 o, in vec2 f) { o = pic(f / iResolution.xy); }"}}, 0.5);
    CHECK(own["code"].get<std::string>().find("float tp()") != std::string::npos);
    CHECK(own["duration"] == 0.5);
    CHECK(transitionEffectFilter(Json{{"type", "dissolve"}}, 1.0).is_null());
}

TEST_CASE("decolor and transition filters, and model and template annotations, are added", "[core][modifiers]")
{
    Project p;
    CommandBus bus;
    addTimelineCommands(bus, p);
    CHECK(findFilterPreset("Decolor: VHS") != nullptr);
    bus.execute("filter.add", {{"start", 0.0}, {"preset", "Decolor: VHS"}});
    const Json effect = transitionEffectFilter(transitionCatalog()[0].contains("effect") ? transitionCatalog()[0] : Json{{"effect", "glitch"}}, 0.6);
    bus.execute("filter.add", {{"start", 1.0}, {"duration", 0.6}, {"scope", "frame"}, {"filters", Json::array({effect})}});

    const Json model = bus.execute("annotation.add", {{"kind", "model"}, {"start", 0.0}, {"params", {{"model", "C:/m/teapot.obj"}, {"spin", 90}}}});
    CHECK(model.contains("id"));
    const Json place = Json{{"x", 0}, {"y", 0}, {"w", 960}, {"h", 1080}};
    const Json params = Json{{"layout", "split"}, {"slots", Json::array({place})}};
    const Json tmpl = bus.execute("annotation.add", {{"kind", "template"}, {"start", 0.0}, {"duration", 5.0}, {"params", params}});
    CHECK(tmpl.contains("id"));
    const Json saved = p.toJson();
    CHECK(Project::fromJson(saved).toJson() == saved);
}
