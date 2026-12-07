// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
#include "awesomecam/core/Captions.hpp"
#include "awesomecam/core/Fillers.hpp"
#include "awesomecam/plugins/CaptionShapes.hpp"

#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <stdexcept>
#include <string>

using namespace awesomecam::core;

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

TEST_CASE("SubRip text reads and writes", "[core][captions]")
{
    const std::string srt = "\xEF\xBB\xBF" "1\r\n00:00:01,000 --> 00:00:03,500\r\nHello\r\nthere\r\n\r\n"
                            "2\n00:01:02.250 --> 00:01:04,000\nSecond\n\n\n"
                            "3\n00:00:09,000 --> 00:00:08,000\nBackwards: dropped\n";
    const auto caps = parseSrt(srt);
    REQUIRE(caps.size() == 2);
    CHECK(caps[0].start == 1'000'000);
    CHECK(caps[0].end == 3'500'000);
    CHECK(caps[0].text == "Hello\nthere");
    CHECK(caps[1].start == 62'250'000);
    CHECK(toSrt(caps) == "1\n00:00:01,000 --> 00:00:03,500\nHello\nthere\n\n2\n00:01:02,250 --> 00:01:04,000\nSecond\n\n");
    CHECK(parseSrt(toSrt(caps)).size() == 2);
    CHECK_THROWS_AS(parseSrt("just some text\n"), std::invalid_argument);
    // Positions after the end time are ignored; a bad time drops its block.
    CHECK(parseSrt("1\n00:00:10,000 --> 00:00:11,000 X1:40 X2:600\nPositioned\n\n2\n00:00:12,000 --> 00:61:00,000\nBad\n").size() == 1);
}

TEST_CASE("captions are clips on one caption track, imported and exported as SubRip", "[core][captions]")
{
    Project p;
    CommandBus bus;
    addTimelineCommands(bus, p);
    const Json c = bus.execute("caption.add", {{"start", 1.0}, {"text", "First"}});
    REQUIRE(p.tracks.size() == 1);
    CHECK(p.tracks[0].kind == "caption");
    CHECK(failure(bus, "caption.add", {{"start", 2.0}, {"text", "Overlaps"}}).find("overlap") != std::string::npos);
    bus.execute("caption.set", {{"clip", c["id"]}, {"text", "Changed"}});
    CHECK(p.tracks[0].clips[0].params["text"] == "Changed");

    // Imported: one undo step, shifted, and skipping what lands on an existing caption.
    const Json r = bus.execute("captions.import", {{"srt", "1\n00:00:00,000 --> 00:00:01,000\nA\n\n2\n00:00:05,000 --> 00:00:06,000\nB\n"},
                                                   {"offset", 1.5}});
    CHECK(r["added"] == 1);
    CHECK(r["skipped"] == 1);
    CHECK(bus.execute("captions.srt", Json::object())["srt"] ==
          "1\n00:00:01,000 --> 00:00:04,000\nChanged\n\n2\n00:00:06,500 --> 00:00:07,500\nB\n\n");
    bus.undo();
    CHECK(p.tracks[0].clips.size() == 1);
    CHECK(!failure(bus, "captions.import", {{"srt", "nothing"}}).empty());

    // Replace drops the old ones; a save and open keeps them.
    bus.execute("captions.import", {{"srt", "1\n00:00:02,000 --> 00:00:03,000\nOnly\n"}, {"replace", true}});
    REQUIRE(p.tracks[0].clips.size() == 1);
    CHECK(p.tracks[0].clips[0].params["text"] == "Only");
    const Json saved = p.toJson();
    CHECK(Project::fromJson(saved).toJson() == saved);

    // Only captions go on the caption track, and captions go nowhere else.
    const auto m = bus.execute("media.add", {{"path", "screen.mkv"}, {"duration", 10.0}})["id"].get<std::string>();
    CHECK(failure(bus, "clip.add", {{"track", p.tracks[0].id}, {"media", m}, {"start", 5.0}}).find("only captions") != std::string::npos);
    const auto video = bus.execute("track.add", {{"name", "Screen"}})["id"].get<std::string>();
    CHECK(failure(bus, "clip.move", {{"clip", p.tracks[0].clips[0].id}, {"start", 0.0}, {"track", video}}).find("caption track") != std::string::npos);
}

TEST_CASE("a caption is drawn as wrapped, centred lines on a box", "[core][captions]")
{
    using namespace awesomecam::plugins;
    const auto lines = captionLines("A short line\nand a much longer second line that will have to wrap somewhere");
    REQUIRE(lines.size() == 3);
    CHECK(lines[0] == "A short line");
    CHECK(lines[1].size() <= kCaptionWrap);
    CHECK(captionLines("one two three four five six seven eight nine ten eleven twelve thirteen fourteen fifteen sixteen seventeen eighteen nineteen twenty twenty-one twenty-two twenty-three").back().ends_with("…"));

    std::vector<Shape> shapes;
    appendCaptionShapes(shapes, "Hello");
    REQUIRE(shapes.size() == 2);
    CHECK(shapes[0].kind == ShapeKind::Rect);
    CHECK(std::abs(shapes[0].x + shapes[0].w / 2 - 960) < 0.01f);
    CHECK(shapes[0].y + shapes[0].h <= 1080);
    CHECK(shapes[1].kind == ShapeKind::Text);
    CHECK(shapes[1].text == "Hello");
    shapes.clear();
    appendCaptionShapes(shapes, "  ");
    CHECK(shapes.empty());
}

TEST_CASE("the caption style sets the captions' size, place, box and colour", "[core][captions]")
{
    using namespace awesomecam::plugins;
    const awesomecam::core::Look look = awesomecam::core::lookOf(
        {{"captionSize", 60.0}, {"captionPosition", "top"}, {"captionBox", false}, {"captionColor", "#ffd60a"}});
    CHECK(look.captions.size == 60);
    CHECK(look.captions.top);
    CHECK_FALSE(look.active()); // the caption style alone leaves the picture full frame

    std::vector<Shape> shapes;
    appendCaptionShapes(shapes, "Hello", look.captions);
    REQUIRE(shapes.size() == 2); // no box: a shadow, then the text
    CHECK(shapes[0].fill.r == 0);
    CHECK(shapes[1].text == "Hello");
    CHECK(shapes[1].size == 60);
    CHECK(shapes[1].y < 200);                 // near the top
    CHECK(shapes[1].fill.b < 0.1f);           // yellow
    CHECK(awesomecam::core::lookOf(awesomecam::core::Json{{"captionSize", 500.0}}).captions.size == 96);
}

TEST_CASE("captions for part of the timeline are cut to it and timed from its start", "[core][captions]")
{
    const std::vector<Caption> all = {{0, 1'000'000, "a"}, {2'000'000, 4'000'000, "b"}, {5'000'000, 6'000'000, "c"}};
    const auto part = captionsInRange(all, 3'000'000, 5'500'000);
    REQUIRE(part.size() == 2);
    CHECK(part[0].text == "b");
    CHECK(part[0].start == 0);
    CHECK(part[0].end == 1'000'000);
    CHECK(part[1].start == 2'000'000);
    CHECK(part[1].end == 2'500'000);
    CHECK(captionsInRange(all, 0).size() == 3);
    CHECK(captionsInRange(all, 6'000'000).empty());
}

TEST_CASE("filler words are found in the captions' word timings, with the pause after them", "[core][captions]")
{
    Project p;
    Track t;
    t.id = "t1";
    t.kind = "caption";
    Clip a;
    a.id = "c1";
    a.plugin = "caption";
    a.start = 1'000'000;
    a.duration = 4'000'000;
    // From the clip's start: "So, um, we open", then "Uh... the file" in the next caption.
    a.params = {{"text", "So, um, we open"},
                {"words", Json::array({Json::array({0.0, 0.3, "So,"}), Json::array({0.5, 0.8, "um,"}), Json::array({1.0, 1.2, "we"}),
                                       Json::array({1.3, 1.6, "open"})})}};
    Clip b;
    b.id = "c2";
    b.plugin = "caption";
    b.start = 5'000'000;
    b.duration = 3'000'000;
    b.params = {{"text", "Uh... erm the file"},
                {"words", Json::array({Json::array({0.0, 0.2, "Uh..."}), Json::array({0.25, 0.4, "erm"}),
                                       Json::array({2.0, 2.3, "the"}), Json::array({2.4, 2.8, "file"})})}};
    t.clips = {a, b};
    p.tracks.push_back(t);

    const auto cuts = fillerCuts(p, defaultFillers());
    REQUIRE(cuts.size() == 2);
    // "um," from 1.5 s up to "we" at 2.0 s.
    CHECK(cuts[0].from == 1'500'000);
    CHECK(cuts[0].to == 2'000'000);
    CHECK(cuts[0].words == std::vector<std::string>{"um,"});
    // "Uh..." and "erm" side by side: one cut, ending at "erm"'s end (the next word is 1.6 s on).
    CHECK(cuts[1].from == 5'000'000);
    CHECK(cuts[1].to == 5'400'000);
    CHECK(cuts[1].words.size() == 2);
    // A list of one's own; a hidden caption track is left alone.
    CHECK(fillerCuts(p, {"OPEN"}).size() == 1);
    CHECK(fillerKey("\"Hmm?\"") == "hmm");
    p.tracks[0].hidden = true;
    CHECK(fillerCuts(p, defaultFillers()).empty());
}
