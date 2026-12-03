// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
// A 3, 2, 1 count in the middle of the screen about to be recorded. It closes before `finished`, and
// `finished` comes a moment later, so the count never ends up in the recording.
import QtQuick
import QtQuick.Controls

Window {
    id: countdown
    property var targetScreen: null
    property int seconds: 3
    property int remaining: 0
    readonly property bool running: tick.running || settle.running
    signal finished()

    flags: Qt.FramelessWindowHint | Qt.WindowStaysOnTopHint | Qt.Tool | Qt.WindowTransparentForInput
    color: "transparent"
    screen: targetScreen
    width: 220
    height: 220
    x: targetScreen ? targetScreen.virtualX + (targetScreen.width - width) / 2 : 0
    y: targetScreen ? targetScreen.virtualY + (targetScreen.height - height) / 2 : 0

    function start() {
        remaining = seconds
        if (remaining <= 0) {
            finished()
            return
        }
        show()
        raise()
        tick.start()
    }

    function startOnScreenNamed(name) {
        const screens = Qt.application.screens
        for (let i = 0; i < screens.length; ++i)
            if (screens[i].name === name) targetScreen = screens[i]
        start()
    }

    function cancel() {
        tick.stop()
        settle.stop()
        close()
    }

    Timer {
        id: tick
        interval: 1000
        repeat: true
        onTriggered: {
            countdown.remaining -= 1
            if (countdown.remaining > 0) return
            stop()
            countdown.close()
            settle.start()
        }
    }

    // Lets the compositor take the count off screen before the first captured frame.
    Timer { id: settle; interval: 200; onTriggered: countdown.finished() }

    Rectangle {
        anchors.fill: parent
        radius: width / 2
        color: "#cc18181b"
        border.color: "#ff6b6b"
        border.width: 4
        Label {
            anchors.centerIn: parent
            text: countdown.remaining
            color: "white"
            font.pixelSize: 120
            font.bold: true
        }
    }
}
