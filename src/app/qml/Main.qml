// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
import QtCore
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs
import CamAwesome

ApplicationWindow {
    id: window
    required property list<string> initialFiles
    property string hardware: "software"
    // --agent turns the agent socket on for this run, whatever the saved setting says.
    property bool agentSocket: false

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
    title: (project.filePath !== "" ? project.filePath.split("/").pop() + (project.modified ? " *" : "") + " - " : "")
           + qsTr("CamAwesome %1").arg(appVersion) + (portableMode ? qsTr(" (portable)") : "")

    ProjectController {
        id: project
        objectName: "project"
    }

    Settings {
        id: agentSettings
        category: "agent"
        property bool enabled: false
    }
    // JSON-RPC for agents and camawesome-cli call: off unless switched on (toolbar) or --agent.
    AgentServer {
        id: agent
        objectName: "agent"
        project: project
        enabled: window.agentSocket || agentSettings.enabled
    }
    Component.onCompleted: if (initialFiles.length > 0) project.addFiles(initialFiles)

    FileDialog {
        id: addDialog
        title: qsTr("Add media")
        fileMode: FileDialog.OpenFiles
        nameFilters: [qsTr("Video (*.mkv *.mp4 *.mov *.webm)"), qsTr("All files (*)")]
        onAccepted: project.addUrls(selectedFiles)
    }
    FileDialog {
        id: openDialog
        title: qsTr("Open project")
        nameFilters: [qsTr("CamAwesome projects (*.camawesome)"), qsTr("All files (*)")]
        onAccepted: project.loadUrl(selectedFile)
    }
    FileDialog {
        id: saveDialog
        title: qsTr("Save project")
        fileMode: FileDialog.SaveFile
        defaultSuffix: "camawesome"
        nameFilters: [qsTr("CamAwesome projects (*.camawesome)")]
        onAccepted: project.saveUrl(selectedFile)
    }
    // S: the selected clip if there is one, else every clip under the playhead.
    function splitClips() {
        if (timeline.selectedClip !== "")
            project.run("clip.split", { clip: timeline.selectedClip, at: preview.position })
        else
            project.splitAt(preview.position)
    }
    function deleteSelected() {
        if (timeline.selectedClip === "") return
        if (project.run("clip.delete", { clip: timeline.selectedClip }) !== undefined) timeline.selectedClip = ""
    }
    function saveProject() {
        if (project.filePath !== "") project.save(project.filePath)
        else saveDialog.open()
    }

    function timecode(seconds) {
        const fps = 60
        const total = Math.max(0, Math.floor(seconds * fps + 1e-6))
        const f = total % fps
        const s = Math.floor(total / fps) % 60
        const m = Math.floor(total / fps / 60)
        return m + ":" + String(s).padStart(2, "0") + "." + String(f).padStart(2, "0")
    }

    header: Column {
        // Unsaved changes from a run that crashed or was killed: offered once, newest first.
        Rectangle {
            id: recoveryBanner
            readonly property var item: project.recoverable.length > 0 ? project.recoverable[0] : null
            visible: item !== null
            width: parent.width
            height: visible ? 44 : 0
            color: "#3b2f12"
            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 12
                anchors.rightMargin: 8
                spacing: 8
                Label {
                    Layout.fillWidth: true
                    elide: Text.ElideRight
                    color: "#fde68a"
                    text: recoveryBanner.item === null ? ""
                          : qsTr("CamAwesome closed before %n change(s) to %1 were saved.", "", recoveryBanner.item.entries)
                                .arg(recoveryBanner.item.file !== "" ? recoveryBanner.item.file.split("/").pop() : qsTr("an unsaved project"))
                }
                Button {
                    text: qsTr("Recover")
                    onClicked: {
                        timeline.selectedClip = ""
                        if (project.recover(recoveryBanner.item.path)) tabs.currentIndex = 1
                    }
                }
                Button { text: qsTr("Discard"); onClicked: project.discardRecovery(recoveryBanner.item.path) }
            }
        }
        TabBar {
            id: tabs
            width: parent.width
            currentIndex: window.initialFiles.length > 0 ? 1 : 0
            TabButton { text: qsTr("Record") }
            TabButton { text: qsTr("Preview") }
        }
    }

    StackLayout {
        anchors.fill: parent
        currentIndex: tabs.currentIndex

        RecorderPage {
            objectName: "recorderPage"
            project: project
            onOpenInPreview: path => {
                if (!project.hasMedia(path)) project.appendFile(path)
                tabs.currentIndex = 1
            }
        }

        ColumnLayout {
            spacing: 0

            // Project and edit actions.
            ToolBar {
                Layout.fillWidth: true
                RowLayout {
                    anchors.fill: parent
                    spacing: 4
                    ToolButton { text: qsTr("New"); onClicked: { timeline.selectedClip = ""; project.newProject() } }
                    ToolButton { text: qsTr("Open…"); onClicked: openDialog.open() }
                    ToolButton { text: qsTr("Save"); onClicked: window.saveProject() }
                    ToolButton { text: qsTr("Save as…"); onClicked: saveDialog.open() }
                    ToolSeparator {}
                    ToolButton { text: qsTr("Add media…"); onClicked: addDialog.open() }
                    ToolButton {
                        text: qsTr("Split")
                        enabled: project.duration > 0
                        onClicked: window.splitClips()
                        ToolTip.visible: hovered
                        ToolTip.text: timeline.selectedClip !== "" ? qsTr("Split the selected clip at the playhead (S)")
                                                                   : qsTr("Split the clips under the playhead (S)")
                    }
                    ToolButton {
                        text: qsTr("Delete")
                        enabled: timeline.selectedClip !== ""
                        onClicked: window.deleteSelected()
                        ToolTip.visible: hovered
                        ToolTip.text: qsTr("Delete the selected clip (Delete)")
                    }
                    ToolSeparator {}
                    ToolButton {
                        text: qsTr("Undo")
                        enabled: project.canUndo
                        onClicked: project.undo()
                        ToolTip.visible: hovered && project.canUndo
                        ToolTip.text: qsTr("Undo %1 (Ctrl+Z)").arg(project.undoText)
                    }
                    ToolButton {
                        text: qsTr("Redo")
                        enabled: project.canRedo
                        onClicked: project.redo()
                        ToolTip.visible: hovered && project.canRedo
                        ToolTip.text: qsTr("Redo %1 (Ctrl+Y)").arg(project.redoText)
                    }
                    Label {
                        Layout.fillWidth: true
                        horizontalAlignment: Text.AlignRight
                        elide: Text.ElideLeft
                        color: "#f87171"
                        text: project.error
                    }
                    ToolSeparator {}
                    ToolButton {
                        text: agent.listening ? (agent.clients > 0 ? qsTr("Agents: %1 connected").arg(agent.clients) : qsTr("Agents: on"))
                                              : qsTr("Agents: off")
                        checkable: true
                        checked: agent.enabled
                        enabled: !window.agentSocket
                        onToggled: agentSettings.enabled = checked
                        ToolTip.visible: hovered
                        ToolTip.text: qsTr("Let local programs and AI agents edit this project through the command bus " +
                                           "(camawesome-cli call). Only your user account can connect.\n%1").arg(agent.status)
                    }
                }
            }

            PreviewItem {
                id: preview
                objectName: "preview"
                Layout.fillWidth: true
                Layout.fillHeight: true
                hardware: window.hardware
                clips: project.clips

                Label {
                    anchors.centerIn: parent
                    visible: project.tracks.length === 0
                    color: "#c8c8cc"
                    horizontalAlignment: Text.AlignHCenter
                    text: qsTr("CamAwesome %1\n\nAdd media, open a project, or start with video files, one per track:\ncamawesome a.mkv b.mkv c.mkv d.mkv").arg(appVersion)
                }
            }

            TimelineStrip {
                id: timeline
                objectName: "timeline"
                Layout.fillWidth: true
                project: project
                position: preview.position
                onSeekRequested: seconds => preview.seek(seconds)
            }

            // Transport.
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
    Shortcut { enabled: tabs.currentIndex === 1; sequence: "S"; onActivated: window.splitClips() }
    Shortcut { enabled: tabs.currentIndex === 1; sequences: [StandardKey.Delete, "Backspace"]; onActivated: window.deleteSelected() }
    Shortcut { enabled: tabs.currentIndex === 1; sequence: "Escape"; onActivated: timeline.selectedClip = "" }
    Shortcut { sequences: [StandardKey.Undo]; onActivated: project.undo() }
    Shortcut { sequences: [StandardKey.Redo, "Ctrl+Y"]; onActivated: project.redo() }
    Shortcut { sequences: [StandardKey.Save]; onActivated: window.saveProject() }
    Shortcut { sequences: [StandardKey.Open]; onActivated: openDialog.open() }
}
