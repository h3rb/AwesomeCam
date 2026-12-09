// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "canawesome/plugins/Shape.hpp"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

namespace canawesome::plugins {

// The plugin API this host runs. A manifest names the API it was written for in "api" (1 if left out).
// API 1 is frozen: later versions of the app only add to it (new shape types, new optional shape fields,
// new manifest keys), so an API 1 plugin keeps working. A change that would break an existing plugin
// raises this number, and the host refuses plugins written for an API newer than its own.
// docs/dev/plugins.md lists what API 1 covers.
inline constexpr int kPluginApi = 1;

// Limits every plugin runs under. A plugin that exceeds them fails that call; the app carries on.
struct PluginLimits {
    std::size_t memoryBytes = 32u << 20;  // JavaScript heap
    std::size_t stackBytes = 256u << 10;  // JavaScript stack
    double callBudgetMs = 8.0;            // one render() call; a frame at 120 Hz is 8.3 ms
};

// A JavaScript plugin in its own QuickJS-ng runtime. The runtime has the language and nothing else: no
// file system, network, timers, modules or host objects, so a plugin can only turn its parameters and the
// time into shapes. Permissions declared in the manifest are refused until the permission prompt exists
// (dev plan: plugins ask, the user agrees).
//
// Plugin contract (main.js, plain script): define `function render(time, params)` returning an array of
// shape objects, e.g. { type: "rect", x, y, w, h, radius, fill: "#ffcc00", stroke: "#000", strokeWidth }.
// Types: rect, ellipse, line (x, y, x2, y2, width), triangle (x, y, x2, y2, x3, y3), text (x, y, text, size,
// align: "left" | "center" | "right", bold). Colours: "#rgb", "#rrggbb", "#rrggbbaa". Every shape takes
// opacity. time is in seconds since the instance started.
//
// Not thread-safe: use one Plugin from one thread.
class Plugin {
public:
    struct Stats {
        std::uint64_t calls = 0;
        double totalMs = 0;
        double maxMs = 0;
        std::uint64_t failures = 0;
    };

    // Reads manifest.json and its "main" script (default main.js) from a plugin folder. The host reads
    // the files; the plugin never can. Throws std::runtime_error with the reason.
    static std::unique_ptr<Plugin> loadFolder(const std::filesystem::path& folder, const PluginLimits& limits = {});
    static std::unique_ptr<Plugin> fromSource(const std::string& manifestJson, const std::string& script,
                                              const PluginLimits& limits = {});
    ~Plugin();
    Plugin(const Plugin&) = delete;
    Plugin& operator=(const Plugin&) = delete;

    [[nodiscard]] const std::string& name() const;
    [[nodiscard]] const std::string& version() const;
    // The plugin API the manifest asks for (see kPluginApi).
    [[nodiscard]] int api() const;

    // An instance is one use of the plugin on the timeline, with its own parameters (a JSON object merged
    // over the manifest's defaults). Returns its id. Throws on invalid JSON.
    int addInstance(const std::string& paramsJson = "{}");
    // Appends the instance's shapes at `time` to `out`. False on failure (exception, over budget, bad
    // return value); lastError() says why and `out` is left as it was.
    bool render(int instance, double time, std::vector<Shape>& out);

    [[nodiscard]] const std::string& lastError() const;
    [[nodiscard]] Stats stats() const;

private:
    Plugin();
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

// "#rgb", "#rrggbb" or "#rrggbbaa"; false for anything else.
bool parseColor(const std::string& text, Color& out);

} // namespace canawesome::plugins
