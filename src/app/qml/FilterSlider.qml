// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// A labelled slider for one filter or particle setting: `moving` while it is dragged (for a live preview),
// `moved` once when it is let go (to save it), with the value shown beside it.
RowLayout {
    id: row
    property string label
    property string tip
    property real from: 0
    property real to: 1
    property real value: 0
    property bool percent: false
    signal moving(real value)
    signal moved(real value)
    spacing: 4

    function shown(v) {
        if (percent) return Math.round(v * 100) + "%"
        const span = Math.abs(to - from)
        return span >= 20 ? Math.round(v).toString() : span >= 2 ? v.toFixed(1) : v.toFixed(2)
    }
    Label { text: row.label }
    Slider {
        id: slider
        implicitWidth: 110
        from: row.from
        to: row.to
        value: row.value
        stepSize: Math.abs(row.to - row.from) >= 20 ? 1 : 0
        onMoved: row.moving(value)
        onPressedChanged: if (!pressed && value !== row.value) row.moved(value)
        ToolTip.visible: hovered || pressed
        ToolTip.text: row.tip + "\n" + row.label + ": " + row.shown(value)
        // A double-click puts the setting back where it was.
        TapHandler {
            acceptedButtons: Qt.LeftButton
            onDoubleTapped: { slider.value = row.value; row.moved(row.value) }
        }
    }
    Label {
        text: row.shown(slider.value)
        color: "#a1a1aa"
        Layout.preferredWidth: 36
    }
}
