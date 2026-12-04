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
    // Renders the timeline to a video file in the background (also export.start on the bus).
    ExportController {
        id: exporter
        objectName: "exporter"
        project: project
    }
    // camawesome project.camawesome opens the project; camawesome a.mkv b.mkv makes a timeline from the files.
    Component.onCompleted: {
        if (initialFiles.length === 1 && initialFiles[0].toLowerCase().endsWith(".camawesome"))
            project.load(initialFiles[0])
        else if (initialFiles.length > 0)
            project.addFiles(initialFiles)
    }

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
    FileDialog {
        id: exportDialog
        title: qsTr("Export video")
        fileMode: FileDialog.SaveFile
        defaultSuffix: "mp4"
        nameFilters: [qsTr("MP4 video (*.mp4)"), qsTr("Matroska video (*.mkv)")]
        onAccepted: exporter.startUrl(selectedFile, 1920, 1080, 60)
    }
    // The selected clip when it is a callout ({id, plugin, params, start, in, duration}), else null.
    readonly property var selectedCallout: {
        const id = timeline.selectedClip
        if (id === "") return null
        for (const o of project.overlays)
            if (o.id === id) return o
        return null
    }
    function addCallout() {
        const r = project.run("callout.add", { start: preview.position, duration: 3, text: qsTr("Note") })
        if (r !== undefined && r !== null) {
            timeline.selectedClip = r.id
            calloutText.forceActiveFocus()
            calloutText.selectAll()
        }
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
                    ToolButton {
                        text: qsTr("Callout")
                        enabled: project.tracks.length > 0
                        onClicked: window.addCallout()
                        ToolTip.visible: hovered
                        ToolTip.text: qsTr("Add a callout at the playhead, 3 s long, on the Callouts track (C)")
                    }
                    TextField {
                        id: calloutText
                        visible: window.selectedCallout !== null
                        Layout.preferredWidth: 220
                        placeholderText: qsTr("Callout text")
                        selectByMouse: true
                        text: window.selectedCallout !== null ? (window.selectedCallout.params.text || "") : ""
                        // Each finished edit is one undo step.
                        onEditingFinished: {
                            if (window.selectedCallout !== null && text !== (window.selectedCallout.params.text || ""))
                                project.run("callout.set", { clip: window.selectedCallout.id, text: text })
                        }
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
                    ToolSeparator {}
                    ToolButton {
                        text: qsTr("Export…")
                        visible: !exporter.exporting
                        enabled: project.duration > 0
                        onClicked: exportDialog.open()
                        ToolTip.visible: hovered
                        ToolTip.text: qsTr("Render the timeline to an MP4 file: 1920×1080, 60 fps, with every clip's sound mixed")
                    }
                    ProgressBar {
                        visible: exporter.exporting
                        Layout.preferredWidth: 140
                        value: exporter.progress
                    }
                    ToolButton {
                        visible: exporter.exporting
                        text: qsTr("Cancel export")
                        onClicked: exporter.cancel()
                    }
                    Label {
                        visible: exporter.status !== ""
                        Layout.maximumWidth: 320
                        elide: Text.ElideMiddle
                        opacity: 0.8
                        text: exporter.exporting ? qsTr("%1%").arg(Math.round(exporter.progress * 100)) : exporter.status
                        ToolTip.visible: statusArea.containsMouse
                        ToolTip.text: exporter.status
                        MouseArea {
                            id: statusArea
                            anchors.fill: parent
                            hoverEnabled: true
                        }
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
                overlays: project.overlays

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
    Shortcut { enabled: tabs.currentIndex === 1 && !calloutText.activeFocus; sequence: "C"; onActivated: window.addCallout() }
    Shortcut { enabled: tabs.currentIndex === 1; sequences: [StandardKey.Delete, "Backspace"]; onActivated: window.deleteSelected() }
    Shortcut { enabled: tabs.currentIndex === 1; sequence: "Escape"; onActivated: timeline.selectedClip = "" }
    Shortcut { enabled: tabs.currentIndex === 1; sequences: [StandardKey.ZoomIn, "Ctrl+=", "="]; onActivated: timeline.zoomIn() }
    Shortcut { enabled: tabs.currentIndex === 1; sequences: [StandardKey.ZoomOut, "-"]; onActivated: timeline.zoomOut() }
    Shortcut { enabled: tabs.currentIndex === 1; sequences: ["Ctrl+0", "0"]; onActivated: timeline.zoomToFit() }
    Shortcut { sequences: [StandardKey.Undo]; onActivated: project.undo() }
    Shortcut { sequences: [StandardKey.Redo, "Ctrl+Y"]; onActivated: project.redo() }
    Shortcut { sequences: [StandardKey.Save]; onActivated: window.saveProject() }
    Shortcut { sequences: [StandardKey.Open]; onActivated: openDialog.open() }
}
