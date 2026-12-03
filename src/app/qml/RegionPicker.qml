// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
// Drag a rectangle over a display to pick the region to record. Covers one screen, dims everything outside
// the selection, and reports the region in the display's physical pixels (what capture crops by).
// Enter or a release over 16 px accepts; Escape or a right click cancels.
import QtQuick
import QtQuick.Controls

Window {
    id: picker
    // The screen to cover (an entry of Qt.application.screens).
    property var targetScreen: null
    signal picked(int x, int y, int width, int height)
    signal cancelled()

    readonly property real dpr: targetScreen ? targetScreen.devicePixelRatio : 1
    property point anchor: Qt.point(0, 0)
    property rect selection: Qt.rect(0, 0, 0, 0)
    property bool dragging: false

    flags: Qt.FramelessWindowHint | Qt.WindowStaysOnTopHint | Qt.Tool
    color: "transparent"
    screen: targetScreen
    x: targetScreen ? targetScreen.virtualX : 0
    y: targetScreen ? targetScreen.virtualY : 0
    width: targetScreen ? targetScreen.width : 800
    height: targetScreen ? targetScreen.height : 600

    function open() {
        selection = Qt.rect(0, 0, 0, 0)
        dragging = false
        showFullScreen()
        raise()
        requestActivate()
        surface.forceActiveFocus()
    }

    function openOnScreenNamed(name) {
        const screens = Qt.application.screens
        for (let i = 0; i < screens.length; ++i)
            if (screens[i].name === name) targetScreen = screens[i]
        open()
    }

    function accept() {
        if (selection.width < 16 || selection.height < 16) return []
        // Logical to physical pixels; even sizes suit the encoder's 4:2:0 output.
        const px = Math.round(selection.x * dpr), py = Math.round(selection.y * dpr)
        const pw = Math.round(selection.width * dpr) & ~1, ph = Math.round(selection.height * dpr) & ~1
        close()
        picked(px, py, pw, ph)
        return [px, py, pw, ph]
    }

    function cancel() {
        close()
        cancelled()
    }

    Item {
        id: surface
        anchors.fill: parent
        focus: true
        Keys.onEscapePressed: picker.cancel()
        Keys.onReturnPressed: picker.accept()
        Keys.onEnterPressed: picker.accept()

        // Dimmed surroundings: four rectangles around the selection (the whole screen before a drag).
        readonly property color dim: "#99000000"
        Rectangle { color: surface.dim; x: 0; y: 0; width: parent.width; height: picker.selection.y }
        Rectangle { color: surface.dim; x: 0; y: picker.selection.y + picker.selection.height; width: parent.width; height: parent.height - y }
        Rectangle { color: surface.dim; x: 0; y: picker.selection.y; width: picker.selection.x; height: picker.selection.height }
        Rectangle {
            color: surface.dim
            x: picker.selection.x + picker.selection.width
            y: picker.selection.y
            width: parent.width - x
            height: picker.selection.height
        }

        Rectangle {
            x: picker.selection.x - 1
            y: picker.selection.y - 1
            width: picker.selection.width + 2
            height: picker.selection.height + 2
            visible: picker.selection.width > 0
            color: "transparent"
            border.color: "#3b82f6"
            border.width: 2
        }

        Label {
            visible: picker.selection.width > 0
            x: Math.min(picker.selection.x, parent.width - width - 8)
            y: picker.selection.y > 32 ? picker.selection.y - 28 : picker.selection.y + picker.selection.height + 6
            padding: 4
            color: "white"
            background: Rectangle { color: "#cc18181b"; radius: 4 }
            text: (Math.round(picker.selection.width * picker.dpr) & ~1) + " × " + (Math.round(picker.selection.height * picker.dpr) & ~1)
        }

        Label {
            anchors.centerIn: parent
            visible: picker.selection.width === 0
            padding: 12
            color: "white"
            font.pixelSize: 18
            background: Rectangle { color: "#cc18181b"; radius: 8 }
            text: qsTr("Drag to choose the region to record. Esc cancels.")
        }

        MouseArea {
            anchors.fill: parent
            acceptedButtons: Qt.LeftButton | Qt.RightButton
            cursorShape: Qt.CrossCursor
            onPressed: mouse => {
                if (mouse.button === Qt.RightButton) {
                    picker.cancel()
                    return
                }
                picker.anchor = Qt.point(mouse.x, mouse.y)
                picker.selection = Qt.rect(mouse.x, mouse.y, 0, 0)
                picker.dragging = true
            }
            onPositionChanged: mouse => {
                if (!picker.dragging) return
                const x0 = Math.max(0, Math.min(picker.anchor.x, mouse.x))
                const y0 = Math.max(0, Math.min(picker.anchor.y, mouse.y))
                const x1 = Math.min(width, Math.max(picker.anchor.x, mouse.x))
                const y1 = Math.min(height, Math.max(picker.anchor.y, mouse.y))
                picker.selection = Qt.rect(x0, y0, x1 - x0, y1 - y0)
            }
            onReleased: mouse => {
                if (mouse.button !== Qt.LeftButton) return
                picker.dragging = false
                picker.accept()
            }
        }
    }
}
