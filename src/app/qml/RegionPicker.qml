// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
// Drag a rectangle anywhere on the desktop to pick the region to record: on any active display, larger than
// one, or across two or more. A window covers each display; the selection lives in physical virtual-desktop
// pixels (what capture records by) and each window draws its share of it. A click without a drag takes the
// whole display under the pointer. Enter accepts; Escape or a right click cancels.
import QtQuick
import QtQuick.Controls
import CanAwesome

Item {
    id: picker
    // The displays to cover, as the recorder lists them ({index, label, x, y, width, height}, physical pixels).
    property var displays: []
    // The display chosen in the Display box (its index): the hint shows there and it takes the keyboard.
    property int preferredDisplay: -1
    // Region in virtual-desktop physical pixels.
    signal picked(int x, int y, int width, int height)
    signal cancelled()

    property bool showing: false
    // The windows exist while this is true. They go a moment after they hide: a window cannot be destroyed
    // inside its own mouse handler, which is where a pick ends.
    property bool alive: false
    property point anchor: Qt.point(0, 0)
    property rect selection: Qt.rect(0, 0, 0, 0)
    property bool dragging: false
    // Where the pointer is, physical: the size label follows it from display to display.
    property point pointer: Qt.point(0, 0)

    // The displays' bounding box: a drag stays inside it (gaps between displays record as black).
    readonly property rect desktop: {
        let x0 = Infinity, y0 = Infinity, x1 = -Infinity, y1 = -Infinity
        for (const d of displays) {
            x0 = Math.min(x0, d.x); y0 = Math.min(y0, d.y)
            x1 = Math.max(x1, d.x + d.width); y1 = Math.max(y1, d.y + d.height)
        }
        return x0 < x1 ? Qt.rect(x0, y0, x1 - x0, y1 - y0) : Qt.rect(0, 0, 0, 0)
    }

    // Where the hint goes: the preferred display when it is listed, else the main one, else the first.
    readonly property int hintDisplay: {
        let main = -1
        for (const d of displays) {
            if (d.index === preferredDisplay) return d.index
            if (main < 0 && d.label.indexOf(", main") >= 0) main = d.index
        }
        return main >= 0 ? main : displays.length > 0 ? displays[0].index : -1
    }

    function contains(d, p) { return p.x >= d.x && p.x < d.x + d.width && p.y >= d.y && p.y < d.y + d.height }

    function displayAt(p) {
        for (const d of displays)
            if (contains(d, p)) return d
        return null
    }

    // The window on a display (by its index), or null; for the self-test.
    function windowFor(index) {
        for (let i = 0; i < windows.count; ++i) {
            const w = windows.objectAt(i)
            if (w && w.display.index === index) return w
        }
        return null
    }

    function open() {
        selection = Qt.rect(0, 0, 0, 0)
        dragging = false
        pointer = ScreenMarks.cursorPos()
        // Fresh windows each time, so each starts on its own display (a window that was full screen once
        // keeps the display it was full screen on).
        alive = false
        alive = true
        showing = true
    }

    // Hides the windows at once, so nothing of the picker reaches a recording that starts right after.
    function close() {
        showing = false
        dragging = false
        for (let i = 0; i < windows.count; ++i) {
            const w = windows.objectAt(i)
            if (w) w.hide()
        }
        Qt.callLater(() => { if (!picker.showing) picker.alive = false })
    }

    function accept() {
        if (selection.width < 16 || selection.height < 16) return []
        // Even sizes suit the encoder's 4:2:0 output.
        const r = [Math.round(selection.x), Math.round(selection.y), Math.round(selection.width) & ~1, Math.round(selection.height) & ~1]
        close()
        picked(r[0], r[1], r[2], r[3])
        return r
    }

    function cancel() {
        close()
        cancelled()
    }

    function press() {
        anchor = ScreenMarks.cursorPos()
        pointer = anchor
        selection = Qt.rect(anchor.x, anchor.y, 0, 0)
        dragging = true
    }

    function drag() {
        if (!dragging) return
        const p = ScreenMarks.cursorPos()
        pointer = p
        const x0 = Math.max(desktop.x, Math.min(anchor.x, p.x))
        const y0 = Math.max(desktop.y, Math.min(anchor.y, p.y))
        const x1 = Math.min(desktop.x + desktop.width, Math.max(anchor.x, p.x))
        const y1 = Math.min(desktop.y + desktop.height, Math.max(anchor.y, p.y))
        selection = Qt.rect(x0, y0, Math.max(0, x1 - x0), Math.max(0, y1 - y0))
    }

    function release() {
        if (!dragging) return
        dragging = false
        // Hardly moved: a click, which takes the whole display it landed on.
        if (selection.width < 16 && selection.height < 16) {
            const d = displayAt(anchor)
            if (d) selection = Qt.rect(d.x, d.y, d.width, d.height)
        }
        accept()
    }

    Instantiator {
        id: windows
        model: picker.alive ? picker.displays : []

        delegate: Window {
            id: cover
            required property var modelData
            readonly property var display: modelData
            readonly property int screenIndex: ScreenMarks.screenAt(display.x + 1, display.y + 1)
            readonly property var target: screenIndex >= 0 ? Qt.application.screens[screenIndex] : null
            // Physical pixels per logical pixel on this display.
            readonly property real dpr: target ? target.devicePixelRatio : 1
            readonly property bool preferred: display.index === picker.hintDisplay
            readonly property bool pointerHere: picker.contains(display, picker.pointer)

            // A physical desktop rectangle in this window's logical pixels.
            function local(r) { return Qt.rect((r.x - display.x) / dpr, (r.y - display.y) / dpr, r.width / dpr, r.height / dpr) }

            objectName: "regionPicker" + display.index
            flags: Qt.FramelessWindowHint | Qt.WindowStaysOnTopHint | Qt.Tool | Qt.NoDropShadowWindowHint
            color: "transparent"
            screen: target
            x: target ? target.virtualX : 0
            y: target ? target.virtualY : 0
            width: target ? target.width : 800
            height: target ? target.height : 600

            Component.onCompleted: {
                if (!target) return
                showFullScreen()
                raise()
                if (preferred) {
                    requestActivate()
                    surface.forceActiveFocus()
                }
            }

            Item {
                id: surface
                anchors.fill: parent
                focus: true
                Keys.onEscapePressed: picker.cancel()
                Keys.onReturnPressed: picker.accept()
                Keys.onEnterPressed: picker.accept()

                ShadeLayer {
                    anchors.fill: parent
                    hole: cover.local(picker.selection)
                }

                // Which display this is, to match the Display box.
                Label {
                    x: 16
                    y: 16
                    padding: 6
                    color: "white"
                    opacity: picker.dragging ? 0.5 : 1
                    background: Rectangle { color: cover.preferred ? "#cc1d4ed8" : "#cc18181b"; radius: 4 }
                    text: cover.display.label
                }

                Label {
                    readonly property rect hole: cover.local(picker.selection)
                    visible: picker.selection.width > 0 && cover.pointerHere
                    x: Math.max(8, Math.min(hole.x, parent.width - width - 8))
                    y: hole.y > 32 ? Math.min(hole.y - 28, parent.height - height - 8)
                                   : Math.min(hole.y + hole.height + 6, parent.height - height - 8)
                    padding: 4
                    color: "white"
                    background: Rectangle { color: "#cc18181b"; radius: 4 }
                    text: (Math.round(picker.selection.width) & ~1) + " × " + (Math.round(picker.selection.height) & ~1)
                }

                Label {
                    anchors.centerIn: parent
                    visible: picker.selection.width === 0 && !picker.dragging && cover.preferred
                    padding: 12
                    horizontalAlignment: Text.AlignHCenter
                    color: "white"
                    font.pixelSize: 18
                    background: Rectangle { color: "#cc18181b"; radius: 8 }
                    text: qsTr("Drag on any display, or across displays, to choose the region to record.\nClick a display to take all of it. Esc cancels.")
                }

                MouseArea {
                    anchors.fill: parent
                    acceptedButtons: Qt.LeftButton | Qt.RightButton
                    hoverEnabled: true
                    cursorShape: Qt.CrossCursor
                    // The window that took the press keeps the mouse while the drag runs onto other displays;
                    // positions come from the system pointer, in physical pixels, so every display's scale agrees.
                    onPressed: mouse => {
                        if (mouse.button === Qt.RightButton) {
                            picker.cancel()
                            return
                        }
                        picker.press()
                    }
                    onPositionChanged: mouse => {
                        if (!picker.dragging) {
                            picker.pointer = ScreenMarks.cursorPos()
                        } else if (!pressed && !(mouse.buttons & Qt.LeftButton)) {
                            // The button came up over another display's window without it seeing the press.
                            picker.release()
                        } else {
                            picker.drag()
                        }
                    }
                    onReleased: mouse => {
                        if (mouse.button === Qt.LeftButton) picker.release()
                    }
                }
            }
        }
    }
}
