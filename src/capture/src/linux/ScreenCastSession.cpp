// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
// Opens a screen-cast session over D-Bus and hands back the PipeWire node that carries the frames.
//
// "portal": org.freedesktop.portal.ScreenCast, the only route a sandboxed (Flatpak) app has and the one that
// works on every Wayland desktop with a portal backend (GNOME, KDE, wlroots). The desktop shows its own
// picker; a restore token saved after the first run lets later runs skip it where the backend allows.
// "mutter": org.gnome.Mutter.ScreenCast, the private API the GNOME portal backend itself calls. No dialog,
// so benches and headless test desktops can run unattended. Same PipeWire stream either way.
#include "LinuxCapture.hpp"

#include <gio/gio.h>
#include <gio/gunixfdlist.h>

#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <random>
#include <stdexcept>

namespace camawesome::capture::linux_detail {

namespace {

constexpr const char* kPortalBus = "org.freedesktop.portal.Desktop";
constexpr const char* kPortalPath = "/org/freedesktop/portal/desktop";
constexpr const char* kScreenCast = "org.freedesktop.portal.ScreenCast";
constexpr const char* kMutterBus = "org.gnome.Mutter.ScreenCast";
constexpr const char* kMutterPath = "/org/gnome/Mutter/ScreenCast";

// Portal cursor modes (bit flags) and Mutter's cursor-mode values.
constexpr guint32 kPortalCursorHidden = 1;
constexpr guint32 kPortalCursorEmbedded = 2;
constexpr guint32 kPortalCursorMetadata = 4;
constexpr guint32 kMutterCursorEmbedded = 1;
constexpr guint32 kMutterCursorMetadata = 2;

constexpr auto kPickerTimeout = std::chrono::minutes(2); // the user may take a while in the picker

[[noreturn]] void fail(const std::string& what, GError* error)
{
    std::string message = what;
    if (error) {
        message += ": ";
        message += error->message;
        g_error_free(error);
    }
    throw std::runtime_error(message);
}

std::string randomToken()
{
    static std::mt19937 rng{std::random_device{}()};
    return "camawesome" + std::to_string(rng() % 1000000000u);
}

std::filesystem::path tokenFile(guint32 types)
{
    const char* state = std::getenv("XDG_STATE_HOME");
    const char* home = std::getenv("HOME");
    std::filesystem::path dir = state && *state ? std::filesystem::path(state)
                                                : std::filesystem::path(home ? home : "/tmp") / ".local/state";
    return dir / "camawesome" / ("screencast-restore-" + std::to_string(types));
}

std::string readToken(guint32 types)
{
    std::ifstream f(tokenFile(types));
    std::string token;
    std::getline(f, token);
    return token;
}

void saveToken(guint32 types, const std::string& token)
{
    std::error_code ec;
    const auto path = tokenFile(types);
    std::filesystem::create_directories(path.parent_path(), ec);
    std::ofstream(path) << token << "\n";
}

// Runs a private main context on this thread so D-Bus signals for this session are dispatched only here.
class MainContext {
public:
    MainContext() : context_(g_main_context_new()) { g_main_context_push_thread_default(context_); }
    ~MainContext()
    {
        g_main_context_pop_thread_default(context_);
        g_main_context_unref(context_);
    }
    MainContext(const MainContext&) = delete;
    MainContext& operator=(const MainContext&) = delete;

    // Iterates until done() or the timeout. Returns false on timeout.
    template <class Done>
    bool runUntil(Done done, std::chrono::milliseconds timeout)
    {
        const auto end = std::chrono::steady_clock::now() + timeout;
        while (!done()) {
            if (std::chrono::steady_clock::now() > end) return false;
            g_main_context_iteration(context_, FALSE);
            if (!g_main_context_pending(context_)) g_usleep(2000);
        }
        return true;
    }

private:
    GMainContext* context_;
};

// ---------------------------------------------------------------------------------------------------------
// Portal

class PortalSession final : public ScreenCastSession {
public:
    PortalSession(const CaptureOptions& options)
    {
        GError* error = nullptr;
        bus_ = g_bus_get_sync(G_BUS_TYPE_SESSION, nullptr, &error);
        if (bus_ == nullptr) fail("no D-Bus session bus", error);

        std::string sender = g_dbus_connection_get_unique_name(bus_) + 1; // ":1.42" -> "1_42"
        for (char& c : sender) if (c == '.') c = '_';
        sender_ = sender;

        const guint32 available = cursorModes();
        guint32 cursor = kPortalCursorEmbedded;
        if (!options.drawCursor && (available & kPortalCursorMetadata)) cursor = kPortalCursorMetadata;
        else if (!(available & kPortalCursorEmbedded) && (available & kPortalCursorHidden)) cursor = kPortalCursorHidden;
        stream_.cursorMetadata = cursor == kPortalCursorMetadata;

        // CreateSession
        {
            const std::string sessionToken = randomToken();
            GVariantBuilder b;
            g_variant_builder_init(&b, G_VARIANT_TYPE_VARDICT);
            g_variant_builder_add(&b, "{sv}", "session_handle_token", g_variant_new_string(sessionToken.c_str()));
            GVariant* results = request("CreateSession", [&](const std::string& handle) {
                g_variant_builder_add(&b, "{sv}", "handle_token", g_variant_new_string(handle.c_str()));
                return g_variant_new("(a{sv})", &b);
            });
            const gchar* session = nullptr;
            if (!g_variant_lookup(results, "session_handle", "&s", &session)) {
                g_variant_unref(results);
                throw std::runtime_error("portal CreateSession returned no session");
            }
            session_ = session;
            g_variant_unref(results);
        }

        // SelectSources
        types_ = options.kind == TargetKind::Window ? 2u : 1u;
        {
            const std::string restore = readToken(types_);
            GVariantBuilder b;
            g_variant_builder_init(&b, G_VARIANT_TYPE_VARDICT);
            g_variant_builder_add(&b, "{sv}", "types", g_variant_new_uint32(types_));
            g_variant_builder_add(&b, "{sv}", "multiple", g_variant_new_boolean(FALSE));
            if (available) g_variant_builder_add(&b, "{sv}", "cursor_mode", g_variant_new_uint32(cursor));
            g_variant_builder_add(&b, "{sv}", "persist_mode", g_variant_new_uint32(2)); // until revoked
            if (!restore.empty()) g_variant_builder_add(&b, "{sv}", "restore_token", g_variant_new_string(restore.c_str()));
            GVariant* results = request("SelectSources", [&](const std::string& handle) {
                g_variant_builder_add(&b, "{sv}", "handle_token", g_variant_new_string(handle.c_str()));
                return g_variant_new("(oa{sv})", session_.c_str(), &b);
            });
            g_variant_unref(results);
        }

        // Start: the desktop shows its picker here.
        {
            GVariantBuilder b;
            g_variant_builder_init(&b, G_VARIANT_TYPE_VARDICT);
            GVariant* results = request("Start", [&](const std::string& handle) {
                g_variant_builder_add(&b, "{sv}", "handle_token", g_variant_new_string(handle.c_str()));
                return g_variant_new("(osa{sv})", session_.c_str(), "", &b);
            }, kPickerTimeout);
            const gchar* token = nullptr;
            if (g_variant_lookup(results, "restore_token", "&s", &token) && token) saveToken(types_, token);
            GVariant* streams = g_variant_lookup_value(results, "streams", G_VARIANT_TYPE("a(ua{sv})"));
            if (streams == nullptr || g_variant_n_children(streams) == 0) {
                if (streams) g_variant_unref(streams);
                g_variant_unref(results);
                throw std::runtime_error("portal returned no stream");
            }
            GVariant* props = nullptr;
            g_variant_get_child(streams, 0, "(u@a{sv})", &stream_.nodeId, &props);
            gint32 x = 0, y = 0, w = 0, h = 0;
            if (g_variant_lookup(props, "position", "(ii)", &x, &y)) {
                stream_.area.x = x;
                stream_.area.y = y;
            }
            if (g_variant_lookup(props, "size", "(ii)", &w, &h)) {
                stream_.area.width = w;
                stream_.area.height = h;
            }
            g_variant_unref(props);
            g_variant_unref(streams);
            g_variant_unref(results);
        }

        // OpenPipeWireRemote: a PipeWire connection that can see only this session's node.
        {
            GVariantBuilder b;
            g_variant_builder_init(&b, G_VARIANT_TYPE_VARDICT);
            GUnixFDList* fds = nullptr;
            GVariant* reply = g_dbus_connection_call_with_unix_fd_list_sync(
                bus_, kPortalBus, kPortalPath, kScreenCast, "OpenPipeWireRemote",
                g_variant_new("(oa{sv})", session_.c_str(), &b), G_VARIANT_TYPE("(h)"), G_DBUS_CALL_FLAGS_NONE, -1,
                nullptr, &fds, nullptr, &error);
            if (reply == nullptr) fail("portal OpenPipeWireRemote", error);
            gint32 index = 0;
            g_variant_get(reply, "(h)", &index);
            g_variant_unref(reply);
            stream_.pipewireFd = g_unix_fd_list_get(fds, index, &error);
            g_object_unref(fds);
            if (stream_.pipewireFd < 0) fail("portal PipeWire fd", error);
        }
        stream_.via = "portal";
        if (const char* desktop = std::getenv("XDG_CURRENT_DESKTOP")) stream_.via += std::string(" (") + desktop + ")";
    }

    ~PortalSession() override
    {
        if (!session_.empty()) {
            g_dbus_connection_call_sync(bus_, kPortalBus, session_.c_str(), "org.freedesktop.portal.Session", "Close",
                                        nullptr, nullptr, G_DBUS_CALL_FLAGS_NONE, 1000, nullptr, nullptr);
        }
        if (bus_) g_object_unref(bus_);
        // The PipeWire fd belongs to the capture's PipeWire context, which closes it.
    }

    const ScreenCastStream& stream() const override { return stream_; }

private:
    guint32 cursorModes()
    {
        GVariant* reply = g_dbus_connection_call_sync(bus_, kPortalBus, kPortalPath, "org.freedesktop.DBus.Properties",
                                                      "Get", g_variant_new("(ss)", kScreenCast, "AvailableCursorModes"),
                                                      G_VARIANT_TYPE("(v)"), G_DBUS_CALL_FLAGS_NONE, 5000, nullptr, nullptr);
        if (reply == nullptr) return 0; // no ScreenCast portal at all; the first request reports it
        GVariant* value = nullptr;
        g_variant_get(reply, "(v)", &value);
        const guint32 modes = g_variant_get_uint32(value);
        g_variant_unref(value);
        g_variant_unref(reply);
        return modes;
    }

    // Calls a portal method that answers through a Request object's Response signal, and waits for it.
    // Returns the results vardict; throws when the user cancels or the call fails.
    template <class MakeArgs>
    GVariant* request(const char* method, MakeArgs makeArgs,
                      std::chrono::milliseconds timeout = std::chrono::seconds(30))
    {
        const std::string handle = randomToken();
        const std::string path = std::string(kPortalPath) + "/request/" + sender_ + "/" + handle;
        struct Pending {
            bool done = false;
            guint32 code = 2;
            GVariant* results = nullptr;
        } pending;
        // Subscribe before calling, so a fast Response cannot be missed.
        const guint id = g_dbus_connection_signal_subscribe(
            bus_, kPortalBus, "org.freedesktop.portal.Request", "Response", path.c_str(), nullptr,
            G_DBUS_SIGNAL_FLAGS_NONE,
            [](GDBusConnection*, const gchar*, const gchar*, const gchar*, const gchar*, GVariant* params, gpointer data) {
                auto* p = static_cast<Pending*>(data);
                g_variant_get(params, "(u@a{sv})", &p->code, &p->results);
                p->done = true;
            },
            &pending, nullptr);
        GError* error = nullptr;
        GVariant* reply = g_dbus_connection_call_sync(bus_, kPortalBus, kPortalPath, kScreenCast, method, makeArgs(handle),
                                                      G_VARIANT_TYPE("(o)"), G_DBUS_CALL_FLAGS_NONE, -1, nullptr, &error);
        if (reply == nullptr) {
            g_dbus_connection_signal_unsubscribe(bus_, id);
            fail(std::string("portal ") + method + " (is xdg-desktop-portal with a ScreenCast backend running?)", error);
        }
        g_variant_unref(reply);
        const bool answered = context_.runUntil([&] { return pending.done; }, timeout);
        g_dbus_connection_signal_unsubscribe(bus_, id);
        if (!answered) throw std::runtime_error(std::string("portal ") + method + ": no answer");
        if (pending.code != 0) {
            if (pending.results) g_variant_unref(pending.results);
            throw std::runtime_error(std::string("portal ") + method +
                                     (pending.code == 1 ? ": cancelled by the user" : ": failed"));
        }
        return pending.results;
    }

    MainContext context_;
    GDBusConnection* bus_ = nullptr;
    std::string sender_;
    std::string session_;
    guint32 types_ = 1;
    ScreenCastStream stream_;
};

// ---------------------------------------------------------------------------------------------------------
// GNOME's private API (no dialog)

class MutterSession final : public ScreenCastSession {
public:
    MutterSession(const CaptureOptions& options, const std::string& connector)
    {
        if (options.kind == TargetKind::Window) throw std::runtime_error("--session mutter records displays only");
        GError* error = nullptr;
        bus_ = g_bus_get_sync(G_BUS_TYPE_SESSION, nullptr, &error);
        if (bus_ == nullptr) fail("no D-Bus session bus", error);

        GVariantBuilder props;
        g_variant_builder_init(&props, G_VARIANT_TYPE_VARDICT);
        GVariant* reply = g_dbus_connection_call_sync(bus_, kMutterBus, kMutterPath, kMutterBus, "CreateSession",
                                                      g_variant_new("(a{sv})", &props), G_VARIANT_TYPE("(o)"),
                                                      G_DBUS_CALL_FLAGS_NONE, 5000, nullptr, &error);
        if (reply == nullptr) fail("mutter CreateSession (is gnome-shell running on this bus?)", error);
        const gchar* session = nullptr;
        g_variant_get(reply, "(&o)", &session);
        session_ = session;
        g_variant_unref(reply);

        const guint32 cursor = options.drawCursor ? kMutterCursorEmbedded : kMutterCursorMetadata;
        stream_.cursorMetadata = cursor == kMutterCursorMetadata;
        GVariantBuilder rec;
        g_variant_builder_init(&rec, G_VARIANT_TYPE_VARDICT);
        g_variant_builder_add(&rec, "{sv}", "cursor-mode", g_variant_new_uint32(cursor));
        // An empty connector records the primary monitor.
        reply = g_dbus_connection_call_sync(bus_, kMutterBus, session_.c_str(), "org.gnome.Mutter.ScreenCast.Session",
                                            "RecordMonitor", g_variant_new("(sa{sv})", connector.c_str(), &rec),
                                            G_VARIANT_TYPE("(o)"), G_DBUS_CALL_FLAGS_NONE, 5000, nullptr, &error);
        if (reply == nullptr) fail("mutter RecordMonitor " + connector, error);
        const gchar* streamPath = nullptr;
        g_variant_get(reply, "(&o)", &streamPath);
        const std::string path = streamPath;
        g_variant_unref(reply);

        bool added = false;
        struct Ctx {
            bool* added;
            std::uint32_t* node;
        } ctx{&added, &stream_.nodeId};
        const guint id = g_dbus_connection_signal_subscribe(
            bus_, kMutterBus, "org.gnome.Mutter.ScreenCast.Stream", "PipeWireStreamAdded", path.c_str(), nullptr,
            G_DBUS_SIGNAL_FLAGS_NONE,
            [](GDBusConnection*, const gchar*, const gchar*, const gchar*, const gchar*, GVariant* params, gpointer data) {
                auto* c = static_cast<Ctx*>(data);
                g_variant_get(params, "(u)", c->node);
                *c->added = true;
            },
            &ctx, nullptr);

        reply = g_dbus_connection_call_sync(bus_, kMutterBus, session_.c_str(), "org.gnome.Mutter.ScreenCast.Session",
                                            "Start", nullptr, nullptr, G_DBUS_CALL_FLAGS_NONE, 5000, nullptr, &error);
        if (reply == nullptr) {
            g_dbus_connection_signal_unsubscribe(bus_, id);
            fail("mutter Start", error);
        }
        g_variant_unref(reply);
        const bool ok = context_.runUntil([&] { return added; }, std::chrono::seconds(10));
        g_dbus_connection_signal_unsubscribe(bus_, id);
        if (!ok) throw std::runtime_error("mutter never announced the PipeWire stream");

        // Stream parameters: size and position in the desktop.
        reply = g_dbus_connection_call_sync(bus_, kMutterBus, path.c_str(), "org.freedesktop.DBus.Properties", "Get",
                                            g_variant_new("(ss)", "org.gnome.Mutter.ScreenCast.Stream", "Parameters"),
                                            G_VARIANT_TYPE("(v)"), G_DBUS_CALL_FLAGS_NONE, 5000, nullptr, nullptr);
        if (reply) {
            GVariant* value = nullptr;
            g_variant_get(reply, "(v)", &value);
            gint32 a = 0, b = 0;
            if (g_variant_lookup(value, "position", "(ii)", &a, &b)) {
                stream_.area.x = a;
                stream_.area.y = b;
            }
            if (g_variant_lookup(value, "size", "(ii)", &a, &b)) {
                stream_.area.width = a;
                stream_.area.height = b;
            }
            g_variant_unref(value);
            g_variant_unref(reply);
        }
        stream_.via = "mutter";
    }

    ~MutterSession() override
    {
        if (!session_.empty()) {
            g_dbus_connection_call_sync(bus_, kMutterBus, session_.c_str(), "org.gnome.Mutter.ScreenCast.Session", "Stop",
                                        nullptr, nullptr, G_DBUS_CALL_FLAGS_NONE, 1000, nullptr, nullptr);
        }
        if (bus_) g_object_unref(bus_);
    }

    const ScreenCastStream& stream() const override { return stream_; }

private:
    MainContext context_;
    GDBusConnection* bus_ = nullptr;
    std::string session_;
    ScreenCastStream stream_;
};

} // namespace

std::unique_ptr<ScreenCastSession> openScreenCast(const CaptureOptions& options, const std::string& connector)
{
    if (options.session == "mutter") return std::make_unique<MutterSession>(options, connector);
    if (options.session == "portal" || options.session.empty()) return std::make_unique<PortalSession>(options);
    throw std::runtime_error("unknown capture session '" + options.session + "' (portal or mutter)");
}

} // namespace camawesome::capture::linux_detail
