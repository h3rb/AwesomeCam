// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
// The recorder: pick what to record, record, and get the file. One recording at a time.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import CamAwesome

Pane {
    id: page
    signal openInPreview(string path)

    padding: 16
    background: Rectangle { color: "#18181b" }

    RecorderController { id: rec; objectName: "recorder" }

    function clock(seconds) {
        const s = Math.max(0, Math.floor(seconds))
        const h = Math.floor(s / 3600), m = Math.floor(s / 60) % 60
        return (h > 0 ? h + ":" : "") + String(m).padStart(2, "0") + ":" + String(s % 60).padStart(2, "0")
    }

    function selectedMics() {
        const ids = []
        for (let i = 0; i < micRepeater.count; ++i) {
            const box = micRepeater.itemAt(i)
            if (box.checked) ids.push(box.deviceId)
        }
        return ids
    }

    function toggle() {
        if (rec.recording) {
            rec.stop()
            return
        }
        const target = sourceDisplay.checked ? "display" : sourceWindow.checked ? "window" : "none"
        rec.start({
            target: target,
            display: displayBox.currentIndex >= 0 ? rec.displays[displayBox.currentIndex].index : 0,
            window: windowBox.currentIndex >= 0 && rec.windows.length > 0 ? rec.windows[windowBox.currentIndex].handle : "0",
            fps: parseInt(fpsBox.currentText),
            microphones: selectedMics(),
            systemAudio: systemAudio.checked,
            camera: cameraBox.currentIndex > 0 ? rec.cameras[cameraBox.currentIndex - 1].id : "",
            format: formatBox.currentText
        })
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 12
        enabled: true

        // Recordings a crash or power cut left without their ending.
        Frame {
            Layout.fillWidth: true
            visible: rec.unfinished.length > 0 && !rec.recording
            background: Rectangle { color: "#3a2e12"; radius: 6 }
            RowLayout {
                anchors.fill: parent
                Label {
                    Layout.fillWidth: true
                    wrapMode: Text.Wrap
                    color: "#f5d78e"
                    text: (rec.unfinished.length === 1
                           ? qsTr("A recording stopped without being closed (the app or the computer stopped).")
                           : qsTr("%1 recordings stopped without being closed (the app or the computer stopped).").arg(rec.unfinished.length))
                          + " " + qsTr("They play, but show no length and seek slowly until repaired.")
                }
                Button { text: qsTr("Repair"); onClicked: rec.recoverUnfinished() }
            }
        }

        GridLayout {
            columns: 2
            columnSpacing: 16
            rowSpacing: 8
            enabled: !rec.recording
            Layout.fillWidth: true

            Label { text: qsTr("Screen") }
            RowLayout {
                RadioButton { id: sourceDisplay; text: qsTr("Display"); checked: true }
                RadioButton { id: sourceWindow; text: qsTr("Window") }
                RadioButton { id: sourceNone; text: qsTr("None") }
            }

            Label { text: sourceWindow.checked ? qsTr("Window") : qsTr("Display"); visible: !sourceNone.checked }
            ComboBox {
                id: displayBox
                visible: sourceDisplay.checked
                Layout.fillWidth: true
                model: rec.displays
                textRole: "label"
                Component.onCompleted: {
                    for (let i = 0; i < rec.displays.length; ++i)
                        if (rec.displays[i].label.indexOf(", main") >= 0) currentIndex = i
                }
            }
            ComboBox {
                id: windowBox
                visible: sourceWindow.checked
                Layout.fillWidth: true
                model: rec.windows
                textRole: "label"
            }

            Label { text: qsTr("Frame rate"); visible: !sourceNone.checked }
            ComboBox {
                id: fpsBox
                visible: !sourceNone.checked
                model: ["30", "60", "120"]
                currentIndex: 1
            }

            Label { text: qsTr("Microphones"); Layout.alignment: Qt.AlignTop }
            ColumnLayout {
                spacing: 0
                Repeater {
                    id: micRepeater
                    model: rec.microphones
                    CheckBox {
                        required property var modelData
                        property string deviceId: modelData.id
                        text: modelData.label
                        checked: modelData.isDefault
                    }
                }
                Label { visible: rec.microphones.length === 0; text: qsTr("No microphones found"); color: "#8a8a90" }
            }

            Label { text: qsTr("Computer audio") }
            CheckBox { id: systemAudio; text: qsTr("Record what the speakers play, on its own track") }

            Label { text: qsTr("Webcam") }
            ComboBox {
                id: cameraBox
                Layout.fillWidth: true
                model: [qsTr("None")].concat(rec.cameras.map(c => c.label))
            }

            Label { text: qsTr("Save to") }
            RowLayout {
                Layout.fillWidth: true
                TextField {
                    Layout.fillWidth: true
                    text: rec.outputFolder
                    onEditingFinished: rec.outputFolder = text
                }
                ComboBox { id: formatBox; model: ["mkv", "mp4"]; implicitWidth: 90 }
            }
        }

        RowLayout {
            spacing: 16
            Button {
                id: recordButton
                text: rec.recording ? qsTr("Stop") : qsTr("Record")
                highlighted: !rec.recording
                font.pixelSize: 18
                implicitWidth: 140
                implicitHeight: 48
                onClicked: page.toggle()
            }
            Label {
                text: page.clock(rec.seconds)
                font.pixelSize: 28
                font.family: "monospace"
                color: rec.recording ? "#ff6b6b" : "#c8c8cc"
                visible: rec.recording || rec.seconds > 0
            }
            Button {
                text: qsTr("Open in preview")
                visible: !rec.recording && rec.lastFile !== ""
                onClicked: page.openInPreview(rec.lastFile)
            }
            Item { Layout.fillWidth: true }
            Button { text: qsTr("Refresh devices"); enabled: !rec.recording; onClicked: rec.refresh() }
        }

        // Live tracks: frames written, frames dropped, and how loud each audio track has been.
        Repeater {
            model: rec.tracks
            RowLayout {
                required property var modelData
                Layout.fillWidth: true
                spacing: 12
                Label { text: modelData.kind; color: "#8a8a90"; Layout.preferredWidth: 60 }
                Label { text: modelData.title; Layout.preferredWidth: 320; elide: Text.ElideRight }
                Label {
                    visible: modelData.kind === "screen" || modelData.kind === "webcam"
                    text: qsTr("%1 frames, %2 dropped").arg(modelData.frames).arg(modelData.dropped)
                    color: modelData.dropped > 0 ? "#ffb35c" : "#c8c8cc"
                }
                ProgressBar {
                    visible: modelData.kind === "mic" || modelData.kind === "system"
                    from: -60; to: 0
                    value: Math.max(-60, modelData.peakDb)
                    Layout.preferredWidth: 200
                    Accessible.name: qsTr("Loudest so far")
                }
            }
        }

        Label {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            text: rec.message
            color: "#c8c8cc"
        }
        Item { Layout.fillHeight: true }
    }

    Shortcut { sequence: "Ctrl+Shift+R"; onActivated: page.toggle() }
}
