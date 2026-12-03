// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls

// The project's tracks as rows of clips under the preview. Click to move the playhead; drag a clip
// sideways to move it (one undoable clip.move when you let go).
Rectangle {
    id: strip
    required property ProjectController project
    required property real position     // playhead, seconds
    signal seekRequested(real seconds)

    readonly property real span: Math.max(project.duration * 1.1, 10)
    readonly property real pxPerSecond: (width - header) / span
    readonly property int header: 96
    readonly property int rowHeight: 34

    color: "#151517"
    implicitHeight: Math.max(1, project.tracks.length) * rowHeight + 8

    function toSeconds(x) { return Math.max(0, (x - header) / pxPerSecond) }

    MouseArea {
        anchors.fill: parent
        onPressed: mouse => strip.seekRequested(strip.toSeconds(mouse.x))
        onPositionChanged: mouse => { if (pressed) strip.seekRequested(strip.toSeconds(mouse.x)) }
    }

    Label {
        anchors.centerIn: parent
        visible: strip.project.tracks.length === 0
        color: "#8a8a90"
        text: qsTr("Add media to start a timeline")
    }

    Column {
        y: 4
        width: parent.width
        Repeater {
            model: strip.project.tracks
            delegate: Item {
                id: row
                required property var modelData
                required property int index
                width: strip.width
                height: strip.rowHeight

                Label {
                    width: strip.header - 8
                    x: 6
                    anchors.verticalCenter: parent.verticalCenter
                    elide: Text.ElideRight
                    color: "#a1a1aa"
                    text: row.modelData.name !== "" ? row.modelData.name : qsTr("Track %1").arg(row.index + 1)
                }

                Repeater {
                    model: row.modelData.clips
                    delegate: Rectangle {
                        id: clip
                        required property var modelData
                        property real dragSeconds: modelData.start
                        x: strip.header + (drag.active ? dragSeconds : modelData.start) * strip.pxPerSecond
                        y: 3
                        width: Math.max(2, modelData.duration * strip.pxPerSecond)
                        height: strip.rowHeight - 6
                        radius: 4
                        color: drag.active ? "#4f7fd8" : "#3a5f9f"
                        border.color: "#6b93e0"

                        Label {
                            anchors.fill: parent
                            anchors.leftMargin: 6
                            verticalAlignment: Text.AlignVCenter
                            elide: Text.ElideRight
                            color: "#f4f4f5"
                            font.pixelSize: 11
                            text: clip.modelData.name
                        }

                        DragHandler {
                            id: drag
                            target: null
                            xAxis.enabled: true
                            yAxis.enabled: false
                            onActiveChanged: {
                                if (active) return
                                if (Math.abs(clip.dragSeconds - clip.modelData.start) > 1e-4)
                                    strip.project.run("clip.move", { clip: clip.modelData.id, start: clip.dragSeconds })
                                clip.dragSeconds = Qt.binding(() => clip.modelData.start)
                            }
                            onTranslationChanged: clip.dragSeconds = Math.max(0, clip.modelData.start + translation.x / strip.pxPerSecond)
                        }
                    }
                }
            }
        }
    }

    // Playhead.
    Rectangle {
        x: strip.header + strip.position * strip.pxPerSecond - 1
        width: 2
        height: parent.height
        color: "#f59e0b"
        visible: strip.project.tracks.length > 0
    }
}
