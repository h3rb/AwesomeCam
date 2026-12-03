// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
#include "camawesome/core/Timeline.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace camawesome::core {

namespace {

Micros toMicros(const Json& seconds)
{
    return static_cast<Micros>(std::llround(seconds.get<double>() * 1e6));
}

double toSeconds(Micros us)
{
    return static_cast<double>(us) / 1e6;
}

// A refusal for something the schema cannot see (no such clip, an overlap): the bus reports it as failed.
[[noreturn]] void refuse(const std::string& why)
{
    throw std::runtime_error(why);
}

Track& trackById(Project& p, const std::string& id)
{
    for (auto& t : p.tracks)
        if (t.id == id) return t;
    refuse("no track " + id);
}

struct ClipRef {
    Track* track;
    std::size_t index;
    Clip& clip() const { return track->clips[index]; }
};

ClipRef clipById(Project& p, const std::string& id)
{
    for (auto& t : p.tracks)
        for (std::size_t i = 0; i < t.clips.size(); ++i)
            if (t.clips[i].id == id) return {&t, i};
    refuse("no clip " + id);
}

const Media& mediaFor(const Project& p, const Clip& c)
{
    const Media* m = p.findMedia(c.media);
    if (m == nullptr) refuse("no media " + c.media);
    return *m;
}

// Puts `c` on `t` in start order, refusing an overlap with any other clip there.
void place(Track& t, Clip c)
{
    if (c.start < 0) refuse("a clip cannot start before 0 s");
    for (const auto& other : t.clips) {
        if (other.id != c.id && c.start < other.end() && other.start < c.end()) {
            refuse("clip would overlap " + other.id + " on " + t.id + " (" + std::to_string(toSeconds(other.start)) + " s to " +
                   std::to_string(toSeconds(other.end())) + " s)");
        }
    }
    const auto at = std::lower_bound(t.clips.begin(), t.clips.end(), c.start, [](const Clip& a, Micros s) { return a.start < s; });
    t.clips.insert(at, std::move(c));
}

std::string newId(Project& p, char prefix)
{
    return std::string(1, prefix) + std::to_string(p.nextId++);
}

Json clipJson(const Clip& c)
{
    return {{"id", c.id}, {"media", c.media}, {"start", toSeconds(c.start)}, {"in", toSeconds(c.in)}, {"duration", toSeconds(c.duration)}};
}

// Runs `change` on the project; on success the step's undo puts the whole project back as it was.
// Snapshots are simple and always right; per-command inverses can replace them if projects grow large.
template <typename F>
CommandResult changing(Project& p, F change)
{
    Project before = p;
    CommandResult r;
    try {
        r.value = change();
    } catch (...) {
        p = std::move(before); // a refused change leaves nothing half-done
        throw;
    }
    r.undo = [&p, before = std::move(before)] { p = before; };
    return r;
}

Json schema(const char* text)
{
    return Json::parse(text);
}

} // namespace

Micros Project::duration() const
{
    Micros end = 0;
    for (const auto& t : tracks)
        if (!t.clips.empty()) end = std::max(end, t.clips.back().end());
    return end;
}

const Media* Project::findMedia(const std::string& id) const
{
    for (const auto& m : media)
        if (m.id == id) return &m;
    return nullptr;
}

Json Project::toJson() const
{
    Json j = {{"format", "camawesome-project/0"}, {"nextId", nextId}, {"media", Json::array()}, {"tracks", Json::array()}};
    for (const auto& m : media) {
        j["media"].push_back({{"id", m.id}, {"path", m.path}, {"duration", toSeconds(m.duration)}, {"video", m.video}, {"audio", m.audio}});
    }
    for (const auto& t : tracks) {
        Json clips = Json::array();
        for (const auto& c : t.clips) clips.push_back(clipJson(c));
        j["tracks"].push_back({{"id", t.id}, {"kind", t.kind}, {"name", t.name}, {"clips", std::move(clips)}});
    }
    return j;
}

Project Project::fromJson(const Json& j)
{
    try {
        if (j.at("format") != "camawesome-project/0") throw std::invalid_argument("not a camawesome-project/0 document");
        Project p;
        p.nextId = j.at("nextId").get<int>();
        for (const auto& m : j.at("media")) {
            p.media.push_back({m.at("id").get<std::string>(), m.at("path").get<std::string>(), toMicros(m.at("duration")),
                               m.value("video", true), m.value("audio", false)});
        }
        for (const auto& tj : j.at("tracks")) {
            Track t;
            t.id = tj.at("id").get<std::string>();
            t.kind = tj.value("kind", std::string("video"));
            t.name = tj.value("name", std::string());
            for (const auto& c : tj.at("clips")) {
                Clip clip{c.at("id").get<std::string>(), c.at("media").get<std::string>(), toMicros(c.at("start")),
                          toMicros(c.at("in")), toMicros(c.at("duration"))};
                if (p.findMedia(clip.media) == nullptr) throw std::invalid_argument("clip " + clip.id + " uses unknown media " + clip.media);
                place(t, std::move(clip));
            }
            p.tracks.push_back(std::move(t));
        }
        return p;
    } catch (const std::invalid_argument&) {
        throw;
    } catch (const std::exception& e) {
        throw std::invalid_argument(std::string("malformed project: ") + e.what());
    }
}

void addTimelineCommands(CommandBus& bus, Project& p)
{
    bus.add({"media.add", "Add media",
             schema(R"({"type":"object","properties":{"path":{"type":"string","minLength":1},
                        "duration":{"type":"number","minimum":0.001},"video":{"type":"boolean","default":true},
                        "audio":{"type":"boolean","default":false}},"required":["path","duration"],"additionalProperties":false})")},
            [&p](const Json& a) {
                return changing(p, [&] {
                    Media m{newId(p, 'm'), a["path"].get<std::string>(), toMicros(a["duration"]), a["video"].get<bool>(), a["audio"].get<bool>()};
                    p.media.push_back(m);
                    return Json{{"id", m.id}};
                });
            });

    bus.add({"track.add", "Add track",
             schema(R"({"type":"object","properties":{"kind":{"enum":["video","audio"],"default":"video"},
                        "name":{"type":"string","default":""},"at":{"type":"integer","minimum":0}},"additionalProperties":false})")},
            [&p](const Json& a) {
                return changing(p, [&] {
                    Track t;
                    t.id = newId(p, 't');
                    t.kind = a["kind"].get<std::string>();
                    t.name = a["name"].get<std::string>();
                    const auto at = a.contains("at") ? std::min(a["at"].get<std::size_t>(), p.tracks.size()) : p.tracks.size();
                    const std::string id = t.id;
                    p.tracks.insert(p.tracks.begin() + static_cast<std::ptrdiff_t>(at), std::move(t));
                    return Json{{"id", id}, {"index", at}};
                });
            });

    bus.add({"clip.add", "Add clip",
             schema(R"({"type":"object","properties":{"track":{"type":"string"},"media":{"type":"string"},
                        "start":{"type":"number","minimum":0},"in":{"type":"number","minimum":0,"default":0},
                        "duration":{"type":"number","minimum":0.001}},"required":["track","media","start"],
                        "additionalProperties":false})")},
            [&p](const Json& a) {
                return changing(p, [&] {
                    Track& t = trackById(p, a["track"].get<std::string>());
                    const Media* m = p.findMedia(a["media"].get<std::string>());
                    if (m == nullptr) refuse("no media " + a["media"].get<std::string>());
                    Clip c;
                    c.media = m->id;
                    c.start = toMicros(a["start"]);
                    c.in = toMicros(a["in"]);
                    if (c.in >= m->duration) refuse("in point is past the end of " + m->id);
                    c.duration = a.contains("duration") ? toMicros(a["duration"]) : m->duration - c.in;
                    if (c.in + c.duration > m->duration) refuse("clip runs past the end of " + m->id);
                    c.id = newId(p, 'c');
                    Json out = clipJson(c);
                    place(t, std::move(c));
                    return out;
                });
            });

    bus.add({"clip.move", "Move clip",
             schema(R"({"type":"object","properties":{"clip":{"type":"string"},"start":{"type":"number","minimum":0},
                        "track":{"type":"string"}},"required":["clip","start"],"additionalProperties":false})")},
            [&p](const Json& a) {
                return changing(p, [&] {
                    const ClipRef ref = clipById(p, a["clip"].get<std::string>());
                    Clip c = ref.clip();
                    Track& to = a.contains("track") ? trackById(p, a["track"].get<std::string>()) : *ref.track;
                    ref.track->clips.erase(ref.track->clips.begin() + static_cast<std::ptrdiff_t>(ref.index));
                    c.start = toMicros(a["start"]);
                    Json out = clipJson(c);
                    place(to, std::move(c));
                    return out;
                });
            });

    bus.add({"clip.trim", "Trim clip",
             schema(R"({"type":"object","properties":{"clip":{"type":"string"},"edge":{"enum":["start","end"]},
                        "to":{"type":"number","minimum":0}},"required":["clip","edge","to"],"additionalProperties":false})")},
            [&p](const Json& a) {
                return changing(p, [&] {
                    const ClipRef ref = clipById(p, a["clip"].get<std::string>());
                    Clip c = ref.clip();
                    const Media& m = mediaFor(p, c);
                    const Micros to = toMicros(a["to"]);
                    if (a["edge"] == "start") {
                        // The start edge moves on the timeline and in the media together; the end stays put.
                        const Micros shift = to - c.start;
                        if (c.in + shift < 0) refuse("the media starts " + std::to_string(toSeconds(c.in)) + " s before this clip's start");
                        if (c.duration - shift < kMinClip) refuse("trim would leave less than 1 ms");
                        c.start = to;
                        c.in += shift;
                        c.duration -= shift;
                    } else {
                        const Micros duration = to - c.start;
                        if (duration < kMinClip) refuse("trim would leave less than 1 ms");
                        if (c.in + duration > m.duration) refuse("the media ends at " + std::to_string(toSeconds(c.start + m.duration - c.in)) + " s");
                        c.duration = duration;
                    }
                    Track& t = *ref.track;
                    t.clips.erase(t.clips.begin() + static_cast<std::ptrdiff_t>(ref.index));
                    Json out = clipJson(c);
                    place(t, std::move(c));
                    return out;
                });
            });

    bus.add({"clip.split", "Split clip",
             schema(R"({"type":"object","properties":{"clip":{"type":"string"},"at":{"type":"number","minimum":0}},
                        "required":["clip","at"],"additionalProperties":false})")},
            [&p](const Json& a) {
                return changing(p, [&] {
                    const ClipRef ref = clipById(p, a["clip"].get<std::string>());
                    Clip& first = ref.clip();
                    const Micros at = toMicros(a["at"]);
                    if (at - first.start < kMinClip || first.end() - at < kMinClip) refuse("split point must be inside the clip");
                    Clip second = first;
                    second.id = newId(p, 'c');
                    second.start = at;
                    second.in = first.in + (at - first.start);
                    second.duration = first.end() - at;
                    first.duration = at - first.start;
                    Json out = {{"left", first.id}, {"right", second.id}};
                    place(*ref.track, std::move(second));
                    return out;
                });
            });

    bus.add({"clip.delete", "Delete clip",
             schema(R"({"type":"object","properties":{"clip":{"type":"string"}},"required":["clip"],"additionalProperties":false})")},
            [&p](const Json& a) {
                return changing(p, [&] {
                    const ClipRef ref = clipById(p, a["clip"].get<std::string>());
                    ref.track->clips.erase(ref.track->clips.begin() + static_cast<std::ptrdiff_t>(ref.index));
                    return Json();
                });
            });

    bus.add({"project.get", "Get the project", schema(R"({"type":"object","additionalProperties":false})"), false},
            [&p](const Json&) {
                CommandResult r;
                r.value = p.toJson();
                r.value["duration"] = toSeconds(p.duration());
                return r;
            });
}

} // namespace camawesome::core
