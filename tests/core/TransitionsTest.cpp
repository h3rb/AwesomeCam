// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
#include "awesomecam/core/Transitions.hpp"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <string>

using namespace awesomecam::core;

TEST_CASE("a transition is set on a video clip's start, kept by its left half and undone", "[core][transitions]")
{
    Project p;
    CommandBus bus;
    addTimelineCommands(bus, p);
    const auto m = bus.execute("media.add", {{"path", "take.mkv"}, {"duration", 10.0}, {"video", true}})["id"].get<std::string>();
    const auto t = bus.execute("track.add", {})["id"].get<std::string>();
    const std::string a = bus.execute("clip.add", {{"track", t}, {"media", m}, {"start", 0.0}, {"duration", 4.0}})["id"].get<std::string>();
    const std::string b = bus.execute("clip.add", {{"track", t}, {"media", m}, {"start", 4.0}, {"in", 5.0}, {"duration", 4.0}})["id"].get<std::string>();

    bus.execute("clip.set-transition", {{"clip", b}, {"type", "dissolve"}, {"duration", 1.0}});
    auto tr = clipTransitions(p);
    CHECK(tr[b].in.type == "dissolve");
    CHECK(tr[b].in.duration == 1'000'000);
    CHECK(tr[a].extend == 1'000'000); // a touches b: it keeps showing under b's dissolve
    CHECK(tr[a].outType == "dissolve");

    CHECK_THROWS(bus.execute("clip.set-transition", {{"clip", b}, {"type", "dissolve"}, {"duration", 4.5}}));
    CHECK_THROWS(bus.execute("clip.set-transition", {{"clip", b}, {"type", "twirl"}}));

    // Saved and opened again.
    const Json saved = p.toJson();
    CHECK(Project::fromJson(saved).toJson() == saved);

    // Moved apart, b comes in from below and a ends where it did.
    bus.execute("clip.move", {{"clip", b}, {"start", 5.0}});
    tr = clipTransitions(p);
    CHECK(tr[b].in.type == "dissolve");
    CHECK(tr.count(a) == 0);
    bus.undo();

    // A split keeps it on the left half only.
    bus.execute("clip.split", {{"clip", b}, {"at", 6.0}});
    tr = clipTransitions(p);
    CHECK(tr[b].in.type == "dissolve");
    CHECK(tr.count(p.tracks[0].clips[2].id) == 0);
    bus.undo();

    bus.execute("clip.set-transition", {{"clip", b}, {"type", "none"}});
    CHECK(clipTransitions(p).empty());
    bus.undo();
    CHECK(clipTransitions(p)[b].in.type == "dissolve");
}

TEST_CASE("transition looks run from the outgoing clip to the incoming one", "[core][transitions]")
{
    CHECK(transitionLook("dissolve", 0.25, false).opacity == Catch::Approx(0.25));
    CHECK(transitionLook("dissolve", 0.25, true).opacity == 1.0);
    // Through black: the outgoing clip is gone at the middle, the incoming one is not there yet.
    CHECK(transitionLook("fade", 0.5, true).opacity == Catch::Approx(0.0));
    CHECK(transitionLook("fade", 0.5, false).opacity == Catch::Approx(0.0));
    CHECK(transitionLook("fade", 1.0, false).opacity == Catch::Approx(1.0));
    // Push: both move left together, a canvas apart.
    const auto in = transitionLook("push", 0.5, false);
    const auto out = transitionLook("push", 0.5, true);
    CHECK(in.dx - out.dx == Catch::Approx(1.0));
    CHECK(transitionLook("slide", 1.0, false).dx == Catch::Approx(0.0));
    CHECK(transitionLook("zoom", 0.0, false).scale < 1.0);

    // A 4 s clip at 10 s with a 1 s transition in and 0.5 s shown past its end for the next one's push.
    CHECK_FALSE(clipLookAt(10, 4, "fade", 1, 0, "", 9).has_value());
    CHECK(clipLookAt(10, 4, "dissolve", 2, 0, "", 11)->opacity == Catch::Approx(0.5));
    CHECK(clipLookAt(10, 4, "dissolve", 2, 0, "", 13)->opacity == 1.0);
    CHECK_FALSE(clipLookAt(10, 4, "", 0, 0, "", 14).has_value());
    CHECK(clipLookAt(100, 400, "", 0, 50, "push", 525)->dx == Catch::Approx(-0.5));
    CHECK_FALSE(clipLookAt(100, 400, "", 0, 50, "push", 550).has_value());
}

TEST_CASE("a clip can go out at its end, unless the next clip comes in", "[core][transitions]")
{
    Project p;
    CommandBus bus;
    addTimelineCommands(bus, p);
    const auto m = bus.execute("media.add", {{"path", "take.mkv"}, {"duration", 10.0}, {"video", true}})["id"].get<std::string>();
    const auto t = bus.execute("track.add", {})["id"].get<std::string>();
    const std::string a = bus.execute("clip.add", {{"track", t}, {"media", m}, {"start", 0.0}, {"duration", 4.0}})["id"].get<std::string>();
    const std::string b = bus.execute("clip.add", {{"track", t}, {"media", m}, {"start", 4.0}, {"in", 5.0}, {"duration", 4.0}})["id"].get<std::string>();

    bus.execute("clip.set-transition", {{"clip", a}, {"type", "fade"}, {"duration", 1.0}, {"at", "end"}});
    bus.execute("clip.set-transition", {{"clip", b}, {"type", "slide"}, {"duration", 2.0}, {"at", "end"}});
    auto tr = clipTransitions(p);
    CHECK(tr[a].exit.type == "dissolve"); // a fade to nothing fades over its whole length
    CHECK(tr[b].exit.type == "slide");
    CHECK(tr[b].exit.duration == 2'000'000);

    // b's transition in takes the place of a's way out.
    bus.execute("clip.set-transition", {{"clip", b}, {"type", "dissolve"}});
    tr = clipTransitions(p);
    CHECK(tr[a].exit.type.empty());
    CHECK(tr[a].outType == "dissolve");
    bus.undo();

    // A split keeps the way out on the right half.
    bus.execute("clip.split", {{"clip", b}, {"at", 6.0}});
    tr = clipTransitions(p);
    CHECK(tr.count(b) == 0);
    CHECK(tr[p.tracks[0].clips[2].id].exit.type == "slide");
    bus.undo();

    // Its look: the way in, backwards, and to the left.
    CHECK(clipLookAt(0, 400, "", 0, 0, "", 350, "dissolve", 100)->opacity == Catch::Approx(0.5));
    CHECK(clipLookAt(0, 400, "", 0, 0, "", 299, "dissolve", 100)->opacity == 1.0);
    CHECK(clipLookAt(0, 400, "", 0, 0, "", 399, "slide", 100)->dx < -0.9);
    CHECK(clipLookAt(0, 400, "", 0, 0, "", 350, "fade", 100)->opacity == Catch::Approx(0.0));
}
