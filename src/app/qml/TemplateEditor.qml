// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls
import CanAwesome

// The selected template's places on the picture. Drag a place to move it, its corner to size it, and a line
// between two places to move the edge they share: both sides follow, so the layout stays tiled. Click a
// place's label to show the next video track there. Each gesture is one undo step (setTemplate), and the
// clips are fitted into their places again.
Item {
    id: ed
    required property ProjectController project
    property var clip: null // the template clip ({id, params: {slots, gap, ...}}), or null
    required property rect canvas // the canvas (1920 x 1080) in the preview
    readonly property real k: canvas.width / 1920
    visible: clip !== null
    x: canvas.x
    y: canvas.y
    width: canvas.width
    height: canvas.height

    // A list from C++ is array-like, not an Array: copied into one.
    readonly property var saved: clip !== null && clip.params.slots !== undefined && clip.params.slots !== null
                                 ? Array.from(clip.params.slots).map(s => Object.assign({}, s)) : []
    readonly property real gap: clip !== null && clip.params.gap !== undefined ? clip.params.gap : 16
    property var live: null // the places while a gesture runs
    readonly property var slots: live !== null ? live : saved
    readonly property var videoTracks: project.tracks.filter(t => t.kind === "video")

    function copy() { return JSON.parse(JSON.stringify(saved)) }
    function commit() {
        const changed = live
        const id = clip.id
        live = null
        if (changed !== null) Qt.callLater(() => project.setTemplate(id, { slots: changed }))
    }
    function overlap(a0, a1, b0, b1) { return Math.min(a1, b1) - Math.max(a0, b0) > 20 }

    // The edges places share: {across (a line up and down), at, from, to, before: [indexes], after: [indexes]}.
    readonly property var dividers: {
        // From the saved places, so a gesture never re-makes the line being dragged.
        const out = []
        const s = saved
        const reach = gap + 24
        const add = (across, at, from, to, i, j) => {
            let d = out.find(d => d.across === across && Math.abs(d.at - at) < 6)
            if (d === undefined) {
                d = { across: across, at: at, from: from, to: to, before: [], after: [] }
                out.push(d)
            }
            d.from = Math.min(d.from, from)
            d.to = Math.max(d.to, to)
            if (d.before.indexOf(i) < 0) d.before.push(i)
            if (d.after.indexOf(j) < 0) d.after.push(j)
        }
        for (let i = 0; i < s.length; ++i)
            for (let j = 0; j < s.length; ++j) {
                if (i === j) continue
                const a = s[i], b = s[j]
                if (Math.abs(a.x + a.w - b.x) <= reach && b.x >= a.x + a.w - 4 && overlap(a.y, a.y + a.h, b.y, b.y + b.h))
                    add(true, (a.x + a.w + b.x) / 2, Math.min(a.y, b.y), Math.max(a.y + a.h, b.y + b.h), i, j)
                if (Math.abs(a.y + a.h - b.y) <= reach && b.y >= a.y + a.h - 4 && overlap(a.x, a.x + a.w, b.x, b.x + b.w))
                    add(false, (a.y + a.h + b.y) / 2, Math.min(a.x, b.x), Math.max(a.x + a.w, b.x + b.w), i, j)
            }
        return out
    }

    // The places.
    Repeater {
        model: ed.slots.length
        delegate: Rectangle {
            id: place
            required property int index
            readonly property var s: ed.slots[index] || ({ x: 0, y: 0, w: 0, h: 0 })
            objectName: "templateSlot" + index
            x: s.x * ed.k
            y: s.y * ed.k
            width: s.w * ed.k
            height: s.h * ed.k
            color: moveArea.containsMouse || moveArea.pressed ? "#1a38bdf8" : "transparent"
            border.color: "#38bdf8"
            border.width: 1
            radius: s.shape === "circle" ? Math.min(width, height) / 2 : 0
            MouseArea {
                id: moveArea
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: pressed ? Qt.ClosedHandCursor : Qt.OpenHandCursor
                property point from
                onPressed: mouse => {
                    from = mapToItem(ed, mouse.x, mouse.y)
                    ed.live = ed.copy()
                }
                onPositionChanged: mouse => {
                    if (!pressed || ed.live === null) return
                    const p = mapToItem(ed, mouse.x, mouse.y)
                    const next = ed.copy()
                    const t = next[place.index]
                    t.x = Math.round(Math.max(-t.w / 2, Math.min(1920 - t.w / 2, t.x + (p.x - from.x) / ed.k)))
                    t.y = Math.round(Math.max(-t.h / 2, Math.min(1080 - t.h / 2, t.y + (p.y - from.y) / ed.k)))
                    ed.live = next
                }
                onReleased: ed.commit()
                onCanceled: ed.live = null
            }
            // Which track shows here: click for the next video track.
            Label {
                x: 6
                y: 6
                leftPadding: 5
                rightPadding: 5
                font.pixelSize: 11
                readonly property string track: place.s.track || ""
                readonly property var info: ed.videoTracks.find(t => t.id === track)
                text: (place.index + 1) + ". " + (info !== undefined ? (info.name !== "" ? info.name : track) : qsTr("empty"))
                color: "#0b0b0d"
                background: Rectangle { color: "#38bdf8"; radius: 3 }
                MouseArea {
                    anchors.fill: parent
                    cursorShape: Qt.PointingHandCursor
                    onClicked: {
                        const ids = [""].concat(ed.videoTracks.map(t => t.id))
                        const next = ed.copy()
                        next[place.index].track = ids[(ids.indexOf(place.s.track || "") + 1) % ids.length]
                        ed.live = next
                        ed.commit()
                    }
                }
                ToolTip.visible: hovered
                ToolTip.text: qsTr("The track shown in this place. Click for the next one")
            }
            // The corner: this place's size.
            Rectangle {
                width: 12
                height: 12
                radius: 2
                x: parent.width - 6
                y: parent.height - 6
                color: "#38bdf8"
                MouseArea {
                    anchors.fill: parent
                    anchors.margins: -4
                    cursorShape: Qt.SizeFDiagCursor
                    property point from
                    onPressed: mouse => {
                        from = mapToItem(ed, mouse.x, mouse.y)
                        ed.live = ed.copy()
                    }
                    onPositionChanged: mouse => {
                        if (!pressed || ed.live === null) return
                        const p = mapToItem(ed, mouse.x, mouse.y)
                        const next = ed.copy()
                        const t = next[place.index]
                        t.w = Math.round(Math.max(80, t.w + (p.x - from.x) / ed.k))
                        t.h = Math.round(Math.max(60, t.h + (p.y - from.y) / ed.k))
                        ed.live = next
                    }
                    onReleased: ed.commit()
                    onCanceled: ed.live = null
                }
            }
        }
    }

    // The shared edges: dragging one moves both sides.
    Repeater {
        model: ed.dividers.length
        delegate: Rectangle {
            id: divider
            required property int index
            readonly property var d: ed.dividers[index] || ({ across: true, at: 0, from: 0, to: 0, before: [], after: [] })
            objectName: "templateDivider" + index
            property real shift: 0 // while dragged
            x: d.across ? (d.at + shift) * ed.k - 4 : d.from * ed.k
            y: d.across ? d.from * ed.k : (d.at + shift) * ed.k - 4
            width: d.across ? 8 : (d.to - d.from) * ed.k
            height: d.across ? (d.to - d.from) * ed.k : 8
            radius: 4
            color: edgeArea.containsMouse || edgeArea.pressed ? "#f59e0b" : "#8038bdf8"
            MouseArea {
                id: edgeArea
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: divider.d.across ? Qt.SplitHCursor : Qt.SplitVCursor
                property point from
                property var at: null // the divider as pressed: the gesture moves from it
                onPressed: mouse => {
                    from = mapToItem(ed, mouse.x, mouse.y)
                    at = JSON.parse(JSON.stringify(divider.d))
                    ed.live = ed.copy()
                }
                onPositionChanged: mouse => {
                    if (!pressed || at === null) return
                    const p = mapToItem(ed, mouse.x, mouse.y)
                    const next = ed.copy()
                    let move = ((at.across ? p.x - from.x : p.y - from.y) / ed.k)
                    // Every place on both sides keeps at least 80 px.
                    for (const i of at.before) move = Math.max(move, 80 - (at.across ? next[i].w : next[i].h))
                    for (const j of at.after) move = Math.min(move, (at.across ? next[j].w : next[j].h) - 80)
                    move = Math.round(move)
                    divider.shift = move
                    for (const i of at.before) {
                        if (at.across) next[i].w += move
                        else next[i].h += move
                    }
                    for (const j of at.after) {
                        if (at.across) {
                            next[j].x += move
                            next[j].w -= move
                        } else {
                            next[j].y += move
                            next[j].h -= move
                        }
                    }
                    ed.live = next
                }
                onReleased: {
                    at = null
                    divider.shift = 0
                    ed.commit()
                }
                onCanceled: {
                    at = null
                    divider.shift = 0
                    ed.live = null
                }
                ToolTip.visible: containsMouse && !pressed
                ToolTip.text: qsTr("Drag to move this edge: the places on both sides follow")
            }
        }
    }
}
