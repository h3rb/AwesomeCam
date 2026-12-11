// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
// Dims everything but a hole and draws a line round it. The hole is in this item's pixels and may run past its
// edges, or miss it altogether: a region across displays is one hole shared by a window on each display, so its
// outline continues from one screen to the next.
import QtQuick

Item {
    id: shade
    property rect hole: Qt.rect(0, 0, 0, 0)
    property color dim: "#99000000"
    property color edge: "#3b82f6"
    property int edgeWidth: 2
    // Space between the hole and its line.
    property int edgeGap: 1

    readonly property bool hasHole: hole.width > 0 && hole.height > 0
    // The hole clipped to this item; an empty hole leaves nothing undimmed.
    readonly property real x0: hasHole ? Math.max(0, Math.min(width, hole.x)) : 0
    readonly property real y0: hasHole ? Math.max(0, Math.min(height, hole.y)) : 0
    readonly property real x1: hasHole ? Math.max(x0, Math.min(width, hole.x + hole.width)) : 0
    readonly property real y1: hasHole ? Math.max(y0, Math.min(height, hole.y + hole.height)) : 0

    Rectangle { color: shade.dim; x: 0; y: 0; width: shade.width; height: shade.y0 }
    Rectangle { color: shade.dim; x: 0; y: shade.y1; width: shade.width; height: shade.height - shade.y1 }
    Rectangle { color: shade.dim; x: 0; y: shade.y0; width: shade.x0; height: shade.y1 - shade.y0 }
    Rectangle { color: shade.dim; x: shade.x1; y: shade.y0; width: shade.width - shade.x1; height: shade.y1 - shade.y0 }

    Rectangle {
        visible: shade.hasHole && shade.edgeWidth > 0
        x: shade.hole.x - shade.edgeGap - shade.edgeWidth
        y: shade.hole.y - shade.edgeGap - shade.edgeWidth
        width: shade.hole.width + 2 * (shade.edgeGap + shade.edgeWidth)
        height: shade.hole.height + 2 * (shade.edgeGap + shade.edgeWidth)
        color: "transparent"
        border.color: shade.edge
        border.width: shade.edgeWidth
    }
}
