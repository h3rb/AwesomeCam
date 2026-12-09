// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
// What the Record tab will record, shown on the desktop: everything outside a chosen region dimmed, or an
// outline round a chosen window. Clicks go through them, they sit just under the app's window, and they are
// kept out of recordings and screenshots (where the system cannot do that, they hide while recording).
import QtQuick
import AwesomeCam

Item {
    id: marks
    // The app's window: the marks stay under it.
    property var owner: null
    // Shown only while this is true (the Record tab is open).
    property bool active: false
    property bool recording: false

    // Region: the display's physical bounds {x, y, width, height} and the region in it, [x, y, w, h] physical.
    property bool dimOn: false
    property var display: null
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
            marks.place(dimmer)
            marks.place(outline)
        }
    }

    Window {
        id: dimmer
        objectName: "regionDimmer"
        transientParent: null
        flags: Qt.FramelessWindowHint | Qt.Tool | Qt.WindowTransparentForInput | Qt.WindowDoesNotAcceptFocus
               | Qt.NoDropShadowWindowHint
        color: "transparent"
        readonly property int screenIndex: marks.display ? ScreenMarks.screenAt(marks.display.x + 1, marks.display.y + 1) : -1
        readonly property var target: screenIndex >= 0 ? Qt.application.screens[screenIndex] : null
        readonly property real dpr: target ? target.devicePixelRatio : 1
        // The region in this window's (logical) pixels.
        readonly property rect hole: marks.region.length === 4
                                     ? Qt.rect(marks.region[0] / dpr, marks.region[1] / dpr, marks.region[2] / dpr, marks.region[3] / dpr)
                                     : Qt.rect(0, 0, 0, 0)
        screen: target
        x: target ? target.virtualX : 0
        y: target ? target.virtualY : 0
        width: target ? target.width : 0
        height: target ? target.height : 0
        visible: marks.allowed && marks.dimOn && target !== null && marks.region.length === 4
        onVisibleChanged: if (visible) marks.place(dimmer)

        Rectangle { color: marks.dim; x: 0; y: 0; width: parent.width; height: dimmer.hole.y }
        Rectangle { color: marks.dim; x: 0; y: dimmer.hole.y + dimmer.hole.height; width: parent.width; height: parent.height - y }
        Rectangle { color: marks.dim; x: 0; y: dimmer.hole.y; width: dimmer.hole.x; height: dimmer.hole.height }
        Rectangle {
            color: marks.dim
            x: dimmer.hole.x + dimmer.hole.width
            y: dimmer.hole.y
            width: parent.width - x
            height: dimmer.hole.height
        }
        // A thin line just outside the region, so its edge shows on dark content too.
        Rectangle {
            x: dimmer.hole.x - 2
            y: dimmer.hole.y - 2
            width: dimmer.hole.width + 4
            height: dimmer.hole.height + 4
            color: "transparent"
            border.color: marks.edge
            border.width: 2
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
