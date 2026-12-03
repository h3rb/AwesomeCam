// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
#include "camawesome/core/Timeline.hpp"

#include <catch2/catch_test_macros.hpp>

#include <string>

using namespace camawesome::core;

namespace {

std::string failure(CommandBus& bus, const std::string& name, const Json& params)
{
    try {
        bus.execute(name, params);
    } catch (const CommandError& e) {
        return e.what();
    }
    return "ok";
}

} // namespace

TEST_CASE("clips are placed, moved, trimmed, split and deleted through commands", "[core][timeline]")
{
    Project p;
    CommandBus bus;
    addTimelineCommands(bus, p);

    const auto m = bus.execute("media.add", {{"path", "screen.mkv"}, {"duration", 10.0}})["id"].get<std::string>();
    const auto t = bus.execute("track.add", {{"name", "Screen"}})["id"].get<std::string>();
    const auto c = bus.execute("clip.add", {{"track", t}, {"media", m}, {"start", 2.0}, {"in", 1.0}})["id"].get<std::string>();
    CHECK(m == "m1");
    CHECK(t == "t2");
    CHECK(c == "c3");
    REQUIRE(p.tracks[0].clips.size() == 1);
    CHECK(p.tracks[0].clips[0].duration == 9'000'000); // the rest of the media after the in point
    CHECK(p.duration() == 11'000'000);

    bus.execute("clip.move", {{"clip", c}, {"start", 0.5}});
    CHECK(p.tracks[0].clips[0].start == 500'000);

    bus.execute("clip.trim", {{"clip", c}, {"edge", "start"}, {"to", 1.5}}); // cut the first second
    CHECK(p.tracks[0].clips[0].start == 1'500'000);
    CHECK(p.tracks[0].clips[0].in == 2'000'000);
    CHECK(p.tracks[0].clips[0].end() == 9'500'000); // the end stays put

    bus.execute("clip.trim", {{"clip", c}, {"edge", "end"}, {"to", 5.0}});
    CHECK(p.tracks[0].clips[0].duration == 3'500'000);

    const Json halves = bus.execute("clip.split", {{"clip", c}, {"at", 3.0}});
    CHECK(halves == Json{{"left", "c3"}, {"right", "c4"}});
    REQUIRE(p.tracks[0].clips.size() == 2);
    CHECK(p.tracks[0].clips[1].start == 3'000'000);
    CHECK(p.tracks[0].clips[1].in == 3'500'000); // continues where the left half stops
    CHECK(p.tracks[0].clips[1].end() == 5'000'000);

    bus.execute("clip.delete", {{"clip", "c3"}});
    CHECK(p.tracks[0].clips.size() == 1);

    // Undo walks back through every step, to an empty project; redo replays them with the same ids.
    const Json finalState = p.toJson();
    int steps = 0;
    while (bus.canUndo()) {
        bus.undo();
        ++steps;
    }
    CHECK(steps == 8);
    CHECK(p.media.empty());
    CHECK(p.tracks.empty());
    while (bus.canRedo()) bus.redo();
    CHECK(p.toJson() == finalState);
}

TEST_CASE("the timeline refuses overlaps and edits outside the media, leaving the project as it was", "[core][timeline]")
{
    Project p;
    CommandBus bus;
    addTimelineCommands(bus, p);
    bus.execute("media.add", {{"path", "a.mkv"}, {"duration", 4.0}});
    bus.execute("track.add", {});
    bus.execute("clip.add", {{"track", "t2"}, {"media", "m1"}, {"start", 0}});      // c3: 0 to 4 s
    bus.execute("clip.add", {{"track", "t2"}, {"media", "m1"}, {"start", 6}, {"duration", 2}}); // c4: 6 to 8 s
    const Json before = p.toJson();

    CHECK(failure(bus, "clip.add", {{"track", "t2"}, {"media", "m1"}, {"start", 3}}).rfind("clip.add: clip would overlap c3", 0) == 0);
    CHECK(failure(bus, "clip.move", {{"clip", "c4"}, {"start", 3.5}}).rfind("clip.move: clip would overlap c3", 0) == 0);
    CHECK(failure(bus, "clip.trim", {{"clip", "c3"}, {"edge", "end"}, {"to", 5}}) == "clip.trim: the media ends at 4.000000 s");
    CHECK(failure(bus, "clip.trim", {{"clip", "c3"}, {"edge", "start"}, {"to", 4}}) == "clip.trim: trim would leave less than 1 ms");
    CHECK(failure(bus, "clip.split", {{"clip", "c3"}, {"at", 5}}) == "clip.split: split point must be inside the clip");
    CHECK(failure(bus, "clip.add", {{"track", "t9"}, {"media", "m1"}, {"start", 9}}) == "clip.add: no track t9");
    CHECK(failure(bus, "clip.add", {{"track", "t2"}, {"media", "m1"}, {"start", 9}, {"in", 5}}) ==
          "clip.add: in point is past the end of m1");
    CHECK(failure(bus, "track.add", {{"kind", "subtitle"}}) == "params.kind: must be one of [\"video\",\"audio\"]");
    CHECK(p.toJson() == before);
    CHECK(bus.undoLabel() == "Add clip");

    // Moving to another track is fine where there is room.
    bus.execute("track.add", {{"kind", "audio"}});
    bus.execute("clip.move", {{"clip", "c4"}, {"start", 1}, {"track", "t5"}});
    CHECK(p.tracks[1].clips.size() == 1);
    CHECK(p.tracks[0].clips.size() == 1);
}

TEST_CASE("a project round-trips through JSON and bad documents are refused", "[core][timeline]")
{
    Project p;
    CommandBus bus;
    addTimelineCommands(bus, p);
    bus.execute("media.add", {{"path", "C:/Videos/take 1.mkv"}, {"duration", 12.5}, {"audio", true}});
    bus.execute("track.add", {{"name", "Screen"}});
    bus.execute("clip.add", {{"track", "t2"}, {"media", "m1"}, {"start", 1.25}, {"in", 0.5}, {"duration", 3}});

    const Json saved = bus.execute("project.get");
    CHECK(saved["duration"] == 4.25);
    const Project loaded = Project::fromJson(p.toJson());
    CHECK(loaded.toJson() == p.toJson());
    CHECK(loaded.nextId == 4);

    Json bad = p.toJson();
    bad["tracks"][0]["clips"][0]["media"] = "m9";
    CHECK_THROWS_AS(Project::fromJson(bad), std::invalid_argument);
    Json overlapping = p.toJson();
    overlapping["tracks"][0]["clips"].push_back(overlapping["tracks"][0]["clips"][0]);
    overlapping["tracks"][0]["clips"][1]["id"] = "c9";
    CHECK_THROWS_AS(Project::fromJson(overlapping), std::invalid_argument);
    CHECK_THROWS_AS(Project::fromJson(Json{{"format", "something-else"}}), std::invalid_argument);
    CHECK_THROWS_AS(Project::fromJson(Json::object()), std::invalid_argument);
}
