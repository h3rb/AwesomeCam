// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
// The recorder: pick what to record, record, and get the file. One recording at a time.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtCore
import CamAwesome

Pane {
    id: page
    signal openInPreview(string path)
    // Where finished recordings go, and whose command bus gets record.start / record.stop.
    property ProjectController project: null

    padding: 16
    background: Rectangle { color: "#18181b" }

    RecorderController {
        id: rec
        objectName: "recorder"
        project: page.project
        onRecordingFinished: path => {
            if (addToTimelineBox.checked && page.project !== null && !page.project.hasMedia(path))
                page.project.appendFile(path)
        }
    }

    function clock(seconds) {
        const s = Math.max(0, Math.floor(seconds))
        const h = Math.floor(s / 3600), m = Math.floor(s / 60) % 60
        return (h > 0 ? h + ":" : "") + String(m).padStart(2, "0") + ":" + String(s % 60).padStart(2, "0")
    }

    // The region picked on the chosen display, [x, y, width, height] in physical pixels, or [] for all of it.
    property var region: []
    property bool startAfterPick: false

    function screenFor(display) {
        const screens = Qt.application.screens
        for (let i = 0; i < screens.length; ++i)
            if (screens[i].name === display.name) return screens[i]
        // Fall back to position: screens report logical pixels, displays physical ones.
        for (let i = 0; i < screens.length; ++i) {
            const s = screens[i]
            if (Math.abs(s.virtualX * s.devicePixelRatio - display.x) < 2 && Math.abs(s.virtualY * s.devicePixelRatio - display.y) < 2)
                return s
        }
        return screens.length > 0 ? screens[0] : null
    }

    function selectedMics() {
        const ids = []
        for (let i = 0; i < micRepeater.count; ++i) {
            const box = micRepeater.itemAt(i)
            if (box.checked) ids.push(box.deviceId)
        }
        return ids
    }

    // Before-recording preferences, kept between runs.
    Settings {
        category: "recorder"
        property alias countdown: countdownBox.checked
        property alias minimize: minimizeBox.checked
        property alias addToTimeline: addToTimelineBox.checked
    }

    // Brings the window back once the file is closed, if it was minimized for the recording.
    property bool minimizedForRecording: false
    Connections {
        target: rec
        function onRecordingChanged() {
            if (rec.recording || !page.minimizedForRecording) return
            page.minimizedForRecording = false
            page.showWindow()
        }
    }

    property var pendingConfig: null

    function begin(config) {
        if (!rec.start(config)) return
        if (minimizeBox.checked) {
            page.minimizedForRecording = true
            page.Window.window.showMinimized()
        }
    }

    function toggle() {
        if (countdown.running) {
            countdown.cancel()
            page.pendingConfig = null
            return
        }
        if (rec.recording) {
            rec.stop()
            return
        }
        const target = sourceDisplay.checked || sourceRegion.checked ? "display" : sourceWindow.checked ? "window" : "none"
        if (sourceRegion.checked && page.region.length !== 4) {
            page.startAfterPick = true
            regionPicker.targetScreen = page.screenFor(rec.displays[displayBox.currentIndex])
            regionPicker.open()
            return
        }
        const config = {
            target: target,
            display: displayBox.currentIndex >= 0 ? rec.displays[displayBox.currentIndex].index : 0,
            region: sourceRegion.checked ? page.region : [],
            window: windowBox.currentIndex >= 0 && rec.windows.length > 0 ? rec.windows[windowBox.currentIndex].handle : "0",
            fps: parseInt(fpsBox.currentText),
            microphones: selectedMics(),
            systemAudio: systemAudio.checked,
            camera: cameraBox.currentIndex > 0 ? rec.cameras[cameraBox.currentIndex - 1].id : "",
            format: formatBox.currentText
        }
        if (!countdownBox.checked) {
            page.begin(config)
            return
        }
        page.pendingConfig = config
        countdown.targetScreen = target === "none" ? page.Window.window.screen
                                                   : page.screenFor(rec.displays[Math.max(0, displayBox.currentIndex)])
        countdown.start()
    }

    Countdown {
        id: countdown
        objectName: "countdown"
        onFinished: {
            const config = page.pendingConfig
            page.pendingConfig = null
            if (config) page.begin(config)
        }
    }

    function showWindow() {
        const w = page.Window.window
        w.showNormal()
        w.raise()
        w.requestActivate()
    }

    RecordTray {
        id: tray
        objectName: "tray"
        recording: rec.recording
        seconds: rec.seconds
        onToggleRequested: page.toggle()
        onShowRequested: page.showWindow()
        // Quitting mid-recording still closes the file: the controller stops the session on its way out.
        onQuitRequested: Qt.quit()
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
                RadioButton { id: sourceRegion; text: qsTr("Region") }
                RadioButton { id: sourceWindow; text: qsTr("Window") }
                RadioButton { id: sourceNone; text: qsTr("None") }
            }

            Label { text: sourceWindow.checked ? qsTr("Window") : qsTr("Display"); visible: !sourceNone.checked }
            ComboBox {
                id: displayBox
                visible: sourceDisplay.checked || sourceRegion.checked
                onActivated: page.region = []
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

            Label { text: qsTr("Region"); visible: sourceRegion.checked }
            RowLayout {
                visible: sourceRegion.checked
                Button {
                    text: page.region.length === 4 ? qsTr("Choose again…") : qsTr("Choose region…")
                    onClicked: {
                        regionPicker.targetScreen = page.screenFor(rec.displays[displayBox.currentIndex])
                        regionPicker.open()
                    }
                }
                Label {
                    text: page.region.length === 4
                          ? qsTr("%1 × %2 at %3, %4").arg(page.region[2]).arg(page.region[3]).arg(page.region[0]).arg(page.region[1])
                          : qsTr("Not chosen yet: Record asks for it")
                    color: "#8a8a90"
                }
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

            Label { text: qsTr("When I press Record") }
            RowLayout {
                CheckBox { id: countdownBox; text: qsTr("Count down 3, 2, 1"); checked: true }
                CheckBox { id: minimizeBox; text: qsTr("Minimize this window until I stop") }
            }

            Label { text: qsTr("When I stop") }
            CheckBox { id: addToTimelineBox; text: qsTr("Add the recording to the end of the timeline"); checked: true }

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
                text: rec.saving ? qsTr("Saving…") : rec.recording ? qsTr("Stop") : qsTr("Record")
                enabled: !rec.saving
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
            Label {
                text: hotkey.registered ? qsTr("Ctrl+Shift+R from any app") : qsTr("Ctrl+Shift+R")
                color: "#8b8b93"
                visible: !rec.recording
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

    RegionPicker {
        id: regionPicker
        objectName: "regionPicker"
        onPicked: (x, y, w, h) => {
            page.region = [x, y, w, h]
            if (page.startAfterPick) {
                page.startAfterPick = false
                page.toggle()
            }
        }
        onCancelled: page.startAfterPick = false
    }

    // Starts and stops recording from any application; the window shortcut covers platforms without one.
    GlobalShortcut {
        id: hotkey
        objectName: "recordHotkey"
        sequence: "Ctrl+Shift+R"
        onActivated: page.toggle()
    }
    Shortcut { sequence: "Ctrl+Shift+R"; enabled: !hotkey.registered; onActivated: page.toggle() }
}
