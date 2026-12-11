// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
// Lists the Wayland compositor's outputs (wl_output): connector name, mode and refresh rate. The portal picks
// the source itself, so this list only labels displays, gives the refresh rate the bench expects, and names the
// connector for GNOME's direct ScreenCast API. Window lists do not exist on Wayland: the portal asks the user.
#include "LinuxCapture.hpp"

#include <wayland-client.h>

#include <cstring>

namespace canawesome::capture {

namespace {

struct Output {
    wl_output* proxy = nullptr;
    DisplayInfo info;
    int modeWidth = 0;
    int modeHeight = 0;
};

struct Registry {
    std::vector<Output*> outputs;
};

void geometry(void* data, wl_output*, int32_t x, int32_t y, int32_t, int32_t, int32_t, const char* make,
              const char* model, int32_t)
{
    auto* o = static_cast<Output*>(data);
    o->info.bounds.x = x;
    o->info.bounds.y = y;
    if (o->info.name.empty()) o->info.name = std::string(make) + " " + model;
}

void mode(void* data, wl_output*, uint32_t flags, int32_t width, int32_t height, int32_t refreshMilliHz)
{
    if ((flags & WL_OUTPUT_MODE_CURRENT) == 0) return;
    auto* o = static_cast<Output*>(data);
    o->modeWidth = width;
    o->modeHeight = height;
    o->info.refreshHz = refreshMilliHz / 1000.0;
}

void done(void*, wl_output*) {}
void scale(void*, wl_output*, int32_t) {}

void name(void* data, wl_output*, const char* connector)
{
    auto* o = static_cast<Output*>(data);
    o->info.connector = connector;
}

void description(void* data, wl_output*, const char* text)
{
    static_cast<Output*>(data)->info.name = text;
}

const wl_output_listener kOutputListener{geometry, mode, done, scale, name, description};

void global(void* data, wl_registry* registry, uint32_t id, const char* interface, uint32_t version)
{
    if (std::strcmp(interface, wl_output_interface.name) != 0) return;
    auto* r = static_cast<Registry*>(data);
    auto* o = new Output;
    // Version 4 adds the connector name; older compositors still give geometry and modes.
    o->proxy = static_cast<wl_output*>(wl_registry_bind(registry, id, &wl_output_interface, version < 4 ? version : 4));
    wl_output_add_listener(o->proxy, &kOutputListener, o);
    r->outputs.push_back(o);
}

void globalRemove(void*, wl_registry*, uint32_t) {}

const wl_registry_listener kRegistryListener{global, globalRemove};

} // namespace

std::vector<DisplayInfo> listDisplays(bool /*probePower*/)
{
    std::vector<DisplayInfo> result;
    wl_display* display = wl_display_connect(nullptr); // $WAYLAND_DISPLAY
    if (display == nullptr) return result;
    Registry r;
    wl_registry* registry = wl_display_get_registry(display);
    wl_registry_add_listener(registry, &kRegistryListener, &r);
    wl_display_roundtrip(display); // globals
    wl_display_roundtrip(display); // output events
    for (std::size_t i = 0; i < r.outputs.size(); ++i) {
        Output* o = r.outputs[i];
        o->info.index = static_cast<int>(i);
        // wl_output reports the mode in physical pixels; the transform is ignored (rotated screens are rare).
        o->info.bounds.width = o->modeWidth;
        o->info.bounds.height = o->modeHeight;
        o->info.primary = i == 0; // Wayland has no primary output; the first is the best guess
        if (o->info.name.empty()) o->info.name = o->info.connector;
        result.push_back(o->info);
        if (wl_output_get_version(o->proxy) >= 3) {
            wl_output_release(o->proxy);
        } else {
            wl_output_destroy(o->proxy);
        }
        delete o;
    }
    wl_registry_destroy(registry);
    wl_display_disconnect(display);
    return result;
}

std::vector<WindowInfo> listWindows() { return {}; }

} // namespace canawesome::capture
