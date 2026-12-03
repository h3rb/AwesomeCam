// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import CamAwesome

ApplicationWindow {
    id: window
    required property list<string> initialFiles
    property string hardware: "software"

    visible: true
    color: "#121214"
    palette {
        window: "#18181b"
        windowText: "#e4e4e7"
        base: "#232327"
        alternateBase: "#2a2a2e"
        text: "#e4e4e7"
        button: "#2a2a2e"
        buttonText: "#e4e4e7"
        highlight: "#3b82f6"
        highlightedText: "#ffffff"
        placeholderText: "#8a8a90"
        mid: "#3a3a40"
        dark: "#101012"
        light: "#3a3a40"
    }
    title: qsTr("CamAwesome %1").arg(appVersion)

    function timecode(seconds) {
        const fps = 60
        const total = Math.max(0, Math.floor(seconds * fps + 1e-6))
        const f = total % fps
        const s = Math.floor(total / fps) % 60
        const m = Math.floor(total / fps / 60)
        return m + ":" + String(s).padStart(2, "0") + "." + String(f).padStart(2, "0")
    }

    header: TabBar {
        id: tabs
        currentIndex: window.initialFiles.length > 0 ? 1 : 0
        TabButton { text: qsTr("Record") }
        TabButton { text: qsTr("Preview") }
    }

    StackLayout {
        anchors.fill: parent
        currentIndex: tabs.currentIndex

        RecorderPage {
            objectName: "recorderPage"
            onOpenInPreview: path => {
                preview.sources = [path]
                tabs.currentIndex = 1
            }
        }

        ColumnLayout {
            spacing: 0

            PreviewItem {
                id: preview
                objectName: "preview"
                Layout.fillWidth: true
                Layout.fillHeight: true
                hardware: window.hardware
                sources: window.initialFiles

                Label {
                    anchors.centerIn: parent
                    visible: preview.sources.length === 0
                    color: "#c8c8cc"
                    horizontalAlignment: Text.AlignHCenter
                    text: qsTr("CamAwesome %1\n\nStart with up to four video files to preview them as timeline tracks:\ncamawesome a.mkv b.mkv c.mkv d.mkv").arg(appVersion)
                }
            }

            // Transport and timeline.
            Pane {
                Layout.fillWidth: true
                padding: 8

                RowLayout {
                    anchors.fill: parent
                    spacing: 8

                    Button {
                        text: preview.playing ? qsTr("Pause") : qsTr("Play")
                        enabled: preview.duration > 0
                        onClicked: preview.playing ? preview.pause() : preview.play()
                    }
                    Button {
                        text: "◀"
                        enabled: preview.duration > 0
                        onClicked: preview.stepFrames(-1)
                        ToolTip.visible: hovered
                        ToolTip.text: qsTr("Previous frame")
                    }
                    Button {
                        text: "▶"
                        enabled: preview.duration > 0
                        onClicked: preview.stepFrames(1)
                        ToolTip.visible: hovered
                        ToolTip.text: qsTr("Next frame")
                    }
                    Slider {
                        id: scrubber
                        Layout.fillWidth: true
                        from: 0
                        to: Math.max(preview.duration, 0.001)
                        value: preview.position
                        enabled: preview.duration > 0
                        onMoved: preview.seek(value)
                        Accessible.name: qsTr("Timeline position")
                    }
                    Label {
                        text: window.timecode(preview.position) + " / " + window.timecode(preview.duration)
                        font.family: "monospace"
                    }
                }
            }
        }
    }

    Shortcut { enabled: tabs.currentIndex === 1; sequence: "Space"; onActivated: preview.playing ? preview.pause() : preview.play() }
    Shortcut { enabled: tabs.currentIndex === 1; sequence: "Right"; onActivated: preview.stepFrames(1) }
    Shortcut { enabled: tabs.currentIndex === 1; sequence: "Left"; onActivated: preview.stepFrames(-1) }
}
