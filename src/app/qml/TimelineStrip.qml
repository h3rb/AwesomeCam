// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls

// The project's tracks as rows of clips under the preview. Click empty space to move the playhead and
// clear the selection; click a clip to select it. Drag a clip to move it (sideways in time, up or down
// to another track) and drag its edges to trim it. Each gesture is one undoable command when you let
// go. Moves and trims snap to the playhead and to other clips' edges.
Rectangle {
    id: strip
    required property ProjectController project
    required property real position     // playhead, seconds
    property string selectedClip: ""
    signal seekRequested(real seconds)

    readonly property real span: Math.max(project.duration * 1.1, 10)
    readonly property real pxPerSecond: (width - header) / span
    readonly property int header: 96
    readonly property int rowHeight: 34
    readonly property real snapPx: 8

    color: "#151517"
    implicitHeight: Math.max(1, project.tracks.length) * rowHeight + 8

    function toSeconds(x) { return Math.max(0, (x - header) / pxPerSecond) }

    // The nearest snap point to `t` (seconds) within snapPx, or t itself. Points: 0, the playhead, and
    // every clip edge except those of the clip being edited.
    function snap(t, exceptClip) {
        let best = t
        let bestPx = snapPx
        const consider = p => {
            const d = Math.abs(p - t) * pxPerSecond
            if (d < bestPx) { bestPx = d; best = p }
        }
        consider(0)
        consider(position)
        for (const track of project.tracks)
            for (const c of track.clips)
                if (c.id !== exceptClip) { consider(c.start); consider(c.start + c.duration) }
        return best
    }

    // A clip moving to `start`: snap whichever of its edges lands nearer a snap point.
    function snapMove(start, duration, clipId) {
        const s = snap(start, clipId)
        const e = snap(start + duration, clipId) - duration
        if (s === start) return e
        if (e === start) return s
        return Math.abs(s - start) <= Math.abs(e - start) ? s : e
    }

    function trackIndexAt(y) {
        return Math.max(0, Math.min(project.tracks.length - 1, Math.floor((y - 4) / rowHeight)))
    }

    // Commands run after the gesture's handler returns: the change rebuilds these delegates.
    function runLater(name, params) {
        Qt.callLater(() => project.run(name, params))
    }

    MouseArea {
        anchors.fill: parent
        onPressed: mouse => {
            strip.selectedClip = ""
            strip.seekRequested(strip.toSeconds(mouse.x))
        }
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
                z: clipsRepeater.dragging ? 1 : 0

                Label {
                    width: strip.header - 8
                    x: 6
                    anchors.verticalCenter: parent.verticalCenter
                    elide: Text.ElideRight
                    color: "#a1a1aa"
                    text: row.modelData.name !== "" ? row.modelData.name : qsTr("Track %1").arg(row.index + 1)
                }

                Repeater {
                    id: clipsRepeater
                    property bool dragging: false
                    model: row.modelData.clips
                    delegate: Rectangle {
                        id: clip
                        required property var modelData
                        readonly property bool selected: strip.selectedClip === modelData.id
                        // While a gesture runs, the clip shows where it will land.
                        property real liveStart: modelData.start
                        property real liveDuration: modelData.duration
                        property int trackOffset: 0
                        readonly property bool busy: move.active || leftEdge.active || rightEdge.active

                        x: strip.header + (busy ? liveStart : modelData.start) * strip.pxPerSecond
                        y: 3 + trackOffset * strip.rowHeight
                        z: busy ? 2 : 0
                        width: Math.max(2, (busy ? liveDuration : modelData.duration) * strip.pxPerSecond)
                        height: strip.rowHeight - 6
                        radius: 4
                        color: busy ? "#4f7fd8" : selected ? "#4a72c0" : "#3a5f9f"
                        border.color: selected ? "#f4f4f5" : "#6b93e0"
                        border.width: selected ? 2 : 1
                        opacity: move.active && trackOffset !== 0 ? 0.85 : 1

                        function reset() {
                            liveStart = Qt.binding(() => modelData.start)
                            liveDuration = Qt.binding(() => modelData.duration)
                            trackOffset = 0
                        }

                        Label {
                            anchors.fill: parent
                            anchors.leftMargin: 6
                            anchors.rightMargin: 6
                            verticalAlignment: Text.AlignVCenter
                            elide: Text.ElideRight
                            color: "#f4f4f5"
                            font.pixelSize: 11
                            text: clip.modelData.name
                        }

                        // Takes the press, so the strip underneath does not seek or clear the selection; a
                        // drag below still takes over from it.
                        TapHandler {
                            gesturePolicy: TapHandler.WithinBounds
                            onTapped: strip.selectedClip = clip.modelData.id
                        }

                        // The body moves the clip; the grips at its edges trim it. Kept apart so a drag that
                        // starts on a grip never moves the clip.
                        Item {
                            anchors.fill: parent
                            anchors.leftMargin: Math.min(6, clip.width / 4)
                            anchors.rightMargin: Math.min(6, clip.width / 4)

                            DragHandler {
                                id: move
                                target: null
                                onActiveChanged: {
                                    clipsRepeater.dragging = active
                                    if (active) {
                                        strip.selectedClip = clip.modelData.id
                                        return
                                    }
                                    const params = { clip: clip.modelData.id, start: clip.liveStart }
                                    const to = row.index + clip.trackOffset
                                    if (clip.trackOffset !== 0) params.track = strip.project.tracks[to].id
                                    const changed = Math.abs(clip.liveStart - clip.modelData.start) > 1e-6 || clip.trackOffset !== 0
                                    clip.reset()
                                    if (changed) strip.runLater("clip.move", params)
                                }
                                onTranslationChanged: {
                                    const raw = Math.max(0, clip.modelData.start + translation.x / strip.pxPerSecond)
                                    clip.liveStart = Math.max(0, strip.snapMove(raw, clip.modelData.duration, clip.modelData.id))
                                    const rowY = row.y + clip.height / 2 + translation.y + 4
                                    clip.trackOffset = strip.trackIndexAt(rowY) - row.index
                                }
                            }
                        }

                        // Trim handles: a grip at each edge.
                        Rectangle {
                            width: 6
                            height: parent.height
                            radius: 2
                            color: leftEdge.active || leftHover.hovered ? "#f4f4f5" : "transparent"
                            HoverHandler { id: leftHover; cursorShape: Qt.SizeHorCursor }
                            DragHandler {
                                id: leftEdge
                                target: null
                                yAxis.enabled: false
                                onActiveChanged: {
                                    if (active) {
                                        strip.selectedClip = clip.modelData.id
                                        return
                                    }
                                    const to = clip.liveStart
                                    const changed = Math.abs(to - clip.modelData.start) > 1e-6
                                    clip.reset()
                                    if (changed) strip.runLater("clip.trim", { clip: clip.modelData.id, edge: "start", to: to })
                                }
                                onTranslationChanged: {
                                    const end = clip.modelData.start + clip.modelData.duration
                                    let t = strip.snap(clip.modelData.start + translation.x / strip.pxPerSecond, clip.modelData.id)
                                    t = Math.max(0, Math.min(t, end - 0.01))
                                    clip.liveStart = t
                                    clip.liveDuration = end - t
                                }
                            }
                        }
                        Rectangle {
                            width: 6
                            height: parent.height
                            anchors.right: parent.right
                            radius: 2
                            color: rightEdge.active || rightHover.hovered ? "#f4f4f5" : "transparent"
                            HoverHandler { id: rightHover; cursorShape: Qt.SizeHorCursor }
                            DragHandler {
                                id: rightEdge
                                target: null
                                yAxis.enabled: false
                                onActiveChanged: {
                                    if (active) {
                                        strip.selectedClip = clip.modelData.id
                                        return
                                    }
                                    const to = clip.modelData.start + clip.liveDuration
                                    const changed = Math.abs(clip.liveDuration - clip.modelData.duration) > 1e-6
                                    clip.reset()
                                    if (changed) strip.runLater("clip.trim", { clip: clip.modelData.id, edge: "end", to: to })
                                }
                                onTranslationChanged: {
                                    const end = strip.snap(clip.modelData.start + clip.modelData.duration + translation.x / strip.pxPerSecond,
                                                           clip.modelData.id)
                                    clip.liveDuration = Math.max(0.01, end - clip.modelData.start)
                                }
                            }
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
        z: 3
        color: "#f59e0b"
        visible: strip.project.tracks.length > 0
    }
}
