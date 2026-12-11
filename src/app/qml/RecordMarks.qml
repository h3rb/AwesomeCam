// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
// What the Record tab will record, shown on the desktop: everything outside a chosen region dimmed, or an
// outline round a chosen window. Clicks go through them, they sit just under the app's window, and they are
// kept out of recordings and screenshots (where the system cannot do that, they hide while recording).
import QtQuick
import CanAwesome

Item {
    id: marks
    // The app's window: the marks stay under it.
    property var owner: null
    // Shown only while this is true (the Record tab is open).
    property bool active: false
    property bool recording: false

    // Region: the displays to dim (the recorder's list, physical bounds) and the region, [x, y, w, h] in
    // physical virtual-desktop pixels. It may span displays: each display gets a window with its share.
    property bool dimOn: false
    property var displays: []
    property var region: []
    // Window: its handle, as the recorder lists it.
    property bool outlineOn: false
    property string windowHandle: ""

    // False once the system refused to keep a mark out of recordings.
    property bool keptOut: true
    readonly property bool allowed: active && (!recording || keptOut)

    readonly property color dim: "#8c000000"
    readonly property color edge: "#38bdf8"

    function place(w) {
        if (w.visible) marks.keptOut = ScreenMarks.place(w, marks.owner) && marks.keptOut
    }

    // Under the app's window again whenever it comes forward.
    Connections {
        target: marks.owner
        function onActiveChanged() {
            for (let i = 0; i < dimmers.count; ++i) {
                const w = dimmers.objectAt(i)
                if (w) marks.place(w)
            }
            marks.place(outline)
        }
    }

    readonly property bool dimming: marks.allowed && marks.dimOn && marks.region.length === 4
    readonly property rect regionRect: marks.region.length === 4 ? Qt.rect(marks.region[0], marks.region[1], marks.region[2], marks.region[3])
                                                                 : Qt.rect(0, 0, 0, 0)

    // The dimmer on a display (by its index), or null; for the self-test.
    function dimmerFor(index) {
        for (let i = 0; i < dimmers.count; ++i) {
            const w = dimmers.objectAt(i)
            if (w && w.display.index === index) return w
        }
        return null
    }

    Instantiator {
        id: dimmers
        model: marks.displays

        delegate: Window {
            id: dimmer
            required property var modelData
            readonly property var display: modelData
            objectName: "regionDimmer" + display.index
            transientParent: null
            flags: Qt.FramelessWindowHint | Qt.Tool | Qt.WindowTransparentForInput | Qt.WindowDoesNotAcceptFocus
                   | Qt.NoDropShadowWindowHint
            color: "transparent"
            readonly property int screenIndex: ScreenMarks.screenAt(display.x + 1, display.y + 1)
            readonly property var target: screenIndex >= 0 ? Qt.application.screens[screenIndex] : null
            readonly property real dpr: target ? target.devicePixelRatio : 1
            screen: target
            x: target ? target.virtualX : 0
            y: target ? target.virtualY : 0
            width: target ? target.width : 0
            height: target ? target.height : 0
            visible: marks.dimming && target !== null
            onVisibleChanged: if (visible) marks.place(dimmer)

            // A thin line just outside the region, so its edge shows on dark content too.
            ShadeLayer {
                anchors.fill: parent
                dim: marks.dim
                edge: marks.edge
                edgeGap: 0
                hole: Qt.rect((marks.regionRect.x - dimmer.display.x) / dimmer.dpr, (marks.regionRect.y - dimmer.display.y) / dimmer.dpr,
                              marks.regionRect.width / dimmer.dpr, marks.regionRect.height / dimmer.dpr)
            }
        }
    }

    // The chosen window's place, read again as it moves; empty while it is hidden or minimized.
    property rect bounds: Qt.rect(0, 0, 0, 0)
    function readBounds() {
        marks.bounds = marks.windowHandle !== "" && marks.windowHandle !== "0" ? ScreenMarks.windowBounds(marks.windowHandle)
                                                                              : Qt.rect(0, 0, 0, 0)
    }
    onWindowHandleChanged: readBounds()
    Timer {
        interval: 100
        repeat: true
        running: marks.active && marks.outlineOn && marks.windowHandle !== ""
        triggeredOnStart: true
        onTriggered: marks.readBounds()
    }

    Window {
        id: outline
        objectName: "windowOutline"
        transientParent: null
        flags: Qt.FramelessWindowHint | Qt.Tool | Qt.WindowTransparentForInput | Qt.WindowDoesNotAcceptFocus
               | Qt.NoDropShadowWindowHint
        color: "transparent"
        readonly property int pad: 6
        x: marks.bounds.x - pad
        y: marks.bounds.y - pad
        width: Math.max(1, marks.bounds.width + 2 * pad)
        height: Math.max(1, marks.bounds.height + 2 * pad)
        visible: marks.allowed && marks.outlineOn && marks.bounds.width > 0 && marks.bounds.height > 0
        onVisibleChanged: if (visible) marks.place(outline)

        Rectangle {
            anchors.fill: parent
            color: "transparent"
            border.color: marks.edge
            border.width: 4
            radius: 8
        }
    }
}
