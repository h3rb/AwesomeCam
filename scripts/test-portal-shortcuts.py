#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Entergalactic LC
# SPDX-License-Identifier: GPL-3.0-or-later
"""A stand-in for the desktop's GlobalShortcuts portal, for testing the app's global hotkeys on Linux
without a desktop that has one (WSL2, CI, GNOME before 48).

It owns org.freedesktop.portal.Desktop on the session bus, answers CreateSession and BindShortcuts like
xdg-desktop-portal does, prints what the app binds, and then "presses" the shortcuts named with --activate
by sending the Activated signal. Run it on a private bus so it cannot clash with a real portal:

    dbus-run-session -- bash -c '
        python3 scripts/test-portal-shortcuts.py --activate Ctrl+Shift+F24 &
        sleep 1
        QT_QPA_PLATFORM=offscreen build/linux-gcc-debug/src/app/canawesome --hotkey-test'

Needs python3-dbus and python3-gi.
"""
import argparse
import sys

import dbus
import dbus.service
from dbus.mainloop.glib import DBusGMainLoop
from gi.repository import GLib

BUS_NAME = "org.freedesktop.portal.Desktop"
PATH = "/org/freedesktop/portal/desktop"
IFACE = "org.freedesktop.portal.GlobalShortcuts"


def log(*args):
    print("portal:", *args, flush=True)


class Request(dbus.service.Object):
    @dbus.service.signal("org.freedesktop.portal.Request", signature="ua{sv}")
    def Response(self, response, results):
        pass


class Session(dbus.service.Object):
    def __init__(self, bus, path, portal):
        super().__init__(bus, path)
        self.path = path
        self.portal = portal

    @dbus.service.method("org.freedesktop.portal.Session", in_signature="", out_signature="")
    def Close(self):
        log("session closed", self.path)
        self.portal.sessions.pop(self.path, None)
        self.remove_from_connection()


class Portal(dbus.service.Object):
    def __init__(self, bus, activate, deny):
        super().__init__(bus, PATH)
        self.bus = bus
        self.activate = activate
        self.deny = deny
        self.sessions = {}

    def _request(self, sender, token):
        path = "/org/freedesktop/portal/desktop/request/%s/%s" % (sender[1:].replace(".", "_"), token)
        return Request(self.bus, path), path

    def _answer(self, request, response, results):
        # After the method returns, as the real portal does.
        def send():
            request.Response(dbus.UInt32(response), dbus.Dictionary(results, signature="sv"))
            request.remove_from_connection()
            return False
        GLib.timeout_add(20, send)

    @dbus.service.method(IFACE, in_signature="a{sv}", out_signature="o", sender_keyword="sender")
    def CreateSession(self, options, sender=None):
        request, path = self._request(sender, str(options.get("handle_token", "t")))
        session_path = "/org/freedesktop/portal/desktop/session/%s/%s" % (
            sender[1:].replace(".", "_"), str(options.get("session_handle_token", "s")))
        self.sessions[session_path] = Session(self.bus, session_path, self)
        log("session created", session_path)
        self._answer(request, 0, {"session_handle": dbus.String(session_path)})
        return dbus.ObjectPath(path)

    @dbus.service.method(IFACE, in_signature="oa(sa{sv})sa{sv}", out_signature="o", sender_keyword="sender")
    def BindShortcuts(self, session, shortcuts, parent_window, options, sender=None):
        request, path = self._request(sender, str(options.get("handle_token", "t")))
        bound = []
        for sid, props in shortcuts:
            log("bind %s trigger=%s description=%r" % (sid, props.get("preferred_trigger", ""), str(props.get("description", ""))))
            bound.append(dbus.Struct((sid, dbus.Dictionary({"trigger_description": props.get("preferred_trigger", "")}, signature="sv")),
                                     signature="sa{sv}"))
        if self.deny:
            self._answer(request, 1, {})
            return dbus.ObjectPath(path)
        self._answer(request, 0, {"shortcuts": dbus.Array(bound, signature="(sa{sv})")})
        ids = [str(s[0]) for s in shortcuts]
        for i, sid in enumerate(a for a in self.activate if a in ids):
            GLib.timeout_add(300 + 100 * i, self._press, session, sid)
        return dbus.ObjectPath(path)

    def _press(self, session, sid):
        if str(session) not in self.sessions:
            return False  # rebound since: the new session presses it
        log("activate", sid)
        self.Activated(session, sid, dbus.UInt64(0), dbus.Dictionary({}, signature="sv"))
        self.Deactivated(session, sid, dbus.UInt64(0), dbus.Dictionary({}, signature="sv"))
        return False

    @dbus.service.signal(IFACE, signature="osta{sv}")
    def Activated(self, session, shortcut_id, timestamp, options):
        pass

    @dbus.service.signal(IFACE, signature="osta{sv}")
    def Deactivated(self, session, shortcut_id, timestamp, options):
        pass

    @dbus.service.method(dbus.PROPERTIES_IFACE, in_signature="ss", out_signature="v")
    def Get(self, interface, prop):
        if interface == IFACE and prop == "version":
            return dbus.UInt32(1)
        raise dbus.exceptions.DBusException("no such property", name="org.freedesktop.DBus.Error.InvalidArgs")


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("--activate", action="append", default=[], help="shortcut id to press after it is bound")
    parser.add_argument("--deny", action="store_true", help="answer BindShortcuts as if the user said no")
    args = parser.parse_args()
    DBusGMainLoop(set_as_default=True)
    bus = dbus.SessionBus()
    if bus.request_name(BUS_NAME, dbus.bus.NAME_FLAG_DO_NOT_QUEUE) != dbus.bus.REQUEST_NAME_REPLY_PRIMARY_OWNER:
        sys.exit("another portal owns %s on this bus: use dbus-run-session" % BUS_NAME)
    Portal(bus, args.activate, args.deny)
    log("ready")
    GLib.MainLoop().run()


if __name__ == "__main__":
    main()
