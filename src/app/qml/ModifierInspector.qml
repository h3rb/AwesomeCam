// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs
import AwesomeCam

// Settings for the selected template (its style, background and gap; its places are dragged on the
// picture) or 3D model clip (how it turns and moves). Each change is one undo step.
RowLayout {
    id: insp
    required property ProjectController project
    property var clip: null // the selected template or model clip, or null
    readonly property string kind: clip !== null ? clip.plugin : ""
    visible: kind === "template" || kind === "model"
    spacing: 6

    function param(name, fallback) {
        const v = clip !== null ? clip.params[name] : undefined
        return v !== undefined ? v : fallback
    }
    function setTemplate(params) {
        const id = clip.id
        Qt.callLater(() => project.setTemplate(id, params))
    }
    function setModel(params) {
        const id = clip.id
        Qt.callLater(() => project.run("annotation.set", { clip: id, params: params }))
    }

    // Template.
    ComboBox {
        objectName: "templateStyle"
        visible: insp.kind === "template"
        Layout.preferredWidth: 140
        textRole: "text"
        valueRole: "value"
        model: [{ text: qsTr("Style: plain"), value: "plain" }, { text: qsTr("Style: comic"), value: "comic" }, { text: qsTr("Style: film"), value: "film" }]
        currentIndex: count > 0 ? Math.max(0, indexOfValue(insp.param("style", "plain"))) : -1
        onActivated: insp.setTemplate({ style: currentValue })
        ToolTip.visible: hovered
        ToolTip.text: qsTr("Plain; comic (halftone paper and inked panels, like a 1960s or 70s comic); or film (black stock and sprocket holes)")
    }
    Button {
        visible: insp.kind === "template"
        text: qsTr("Background")
        onClicked: backgroundDialog.open()
        contentItem: Row {
            spacing: 6
            Rectangle { width: 14; height: 14; radius: 2; color: insp.param("background", "#101418"); border.color: "#71717a"; anchors.verticalCenter: parent.verticalCenter }
            Label { text: qsTr("Background"); anchors.verticalCenter: parent.verticalCenter }
        }
        ToolTip.visible: hovered
        ToolTip.text: qsTr("The colour behind the pictures")
        ColorDialog {
            id: backgroundDialog
            selectedColor: insp.param("background", "#101418")
            onAccepted: insp.setTemplate({ background: selectedColor.toString().slice(0, 7), image: "" })
        }
    }
    Button {
        visible: insp.kind === "template"
        text: insp.param("image", "") !== "" ? qsTr("Picture ✓") : qsTr("Picture…")
        onClicked: imageDialog.open()
        ToolTip.visible: hovered
        ToolTip.text: insp.param("image", "") !== "" ? qsTr("A picture behind them: %1. Pick a colour to go back to one").arg(insp.param("image", ""))
                                                    : qsTr("Put a picture behind them instead of a colour")
        FileDialog {
            id: imageDialog
            nameFilters: [qsTr("Pictures (*.png *.jpg *.jpeg *.bmp *.webp)")]
            onAccepted: insp.setTemplate({ image: decodeURIComponent(selectedFile.toString().replace(/^file:\/{2,3}/, "")) })
        }
    }
    Button {
        visible: insp.kind === "template" && insp.param("style", "plain") === "comic"
        contentItem: Row {
            spacing: 6
            Rectangle { width: 14; height: 14; radius: 7; color: insp.param("accent", "#e23b2e"); anchors.verticalCenter: parent.verticalCenter }
            Label { text: qsTr("Dots"); anchors.verticalCenter: parent.verticalCenter }
        }
        onClicked: accentDialog.open()
        ToolTip.visible: hovered
        ToolTip.text: qsTr("The colour of the comic's halftone dots")
        ColorDialog {
            id: accentDialog
            selectedColor: insp.param("accent", "#e23b2e")
            onAccepted: insp.setTemplate({ accent: selectedColor.toString().slice(0, 7) })
        }
    }
    Label { visible: insp.kind === "template"; text: qsTr("Gap") }
    SpinBox {
        objectName: "templateGap"
        visible: insp.kind === "template"
        from: 0
        to: 120
        editable: true
        value: insp.param("gap", 16)
        onValueModified: insp.setTemplate({ gap: value })
        ToolTip.visible: hovered
        ToolTip.text: qsTr("Space between the pictures, canvas pixels (sets how near two places count as sharing an edge)")
    }
    Button {
        visible: insp.kind === "template"
        text: qsTr("Fit clips again")
        onClicked: insp.setTemplate({})
        ToolTip.visible: hovered
        ToolTip.text: qsTr("Crop and place the clips under the template into its places again (after adding or moving clips)")
    }

    // 3D model.
    Label { visible: insp.kind === "model"; text: qsTr("Spin") }
    SpinBox {
        objectName: "modelSpin"
        visible: insp.kind === "model"
        from: -720
        to: 720
        stepSize: 15
        editable: true
        value: insp.param("spin", 30)
        onValueModified: insp.setModel({ spin: value })
        ToolTip.visible: hovered
        ToolTip.text: qsTr("Degrees a second it turns about its upright axis (minus turns the other way)")
    }
    Label { visible: insp.kind === "model"; text: qsTr("Tilt") }
    SpinBox {
        visible: insp.kind === "model"
        from: -90
        to: 90
        stepSize: 5
        editable: true
        value: insp.param("tilt", 15)
        onValueModified: insp.setModel({ tilt: value })
        ToolTip.visible: hovered
        ToolTip.text: qsTr("How far it leans toward you, degrees")
    }
    Label { visible: insp.kind === "model"; text: qsTr("Size") }
    SpinBox {
        visible: insp.kind === "model"
        from: 20
        to: 4000
        stepSize: 20
        editable: true
        value: insp.param("size", 480)
        onValueModified: insp.setModel({ size: value })
        ToolTip.visible: hovered
        ToolTip.text: qsTr("How wide it is at the start, canvas pixels")
    }
    ComboBox {
        objectName: "modelMove"
        visible: insp.kind === "model"
        Layout.preferredWidth: 150
        textRole: "text"
        valueRole: "value"
        model: [{ text: qsTr("Stays put"), value: "none" }, { text: qsTr("Glides"), value: "ease" },
                { text: qsTr("Arcs"), value: "arc" }, { text: qsTr("Bounces in"), value: "bounce" }]
        // With no end point it stays where it starts, whatever its move.
        currentIndex: count > 0 ? Math.max(0, indexOfValue(insp.param("endX", -1) < 0 ? "none" : insp.param("move", "ease"))) : -1
        onActivated: {
            const params = currentValue === "none" ? { endX: -1, endY: -1 } : { move: currentValue }
            // Somewhere to go: across the picture, unless it already has an end.
            if (currentValue !== "none" && insp.param("endX", -1) < 0) {
                params.endX = 1920 - insp.param("x", 960)
                params.endY = insp.param("y", 540)
            }
            insp.setModel(params)
        }
        ToolTip.visible: hovered
        ToolTip.text: qsTr("How it travels from where it starts to where it ends during the clip. Drag the end point on the picture")
    }
    Button {
        visible: insp.kind === "model"
        contentItem: Row {
            spacing: 6
            Rectangle { width: 14; height: 14; radius: 2; color: insp.param("color", "#d8dde6"); anchors.verticalCenter: parent.verticalCenter }
            Label { text: qsTr("Colour"); anchors.verticalCenter: parent.verticalCenter }
        }
        onClicked: modelColor.open()
        ToolTip.visible: hovered
        ToolTip.text: qsTr("The model's colour (it is lit from the upper left)")
        ColorDialog {
            id: modelColor
            selectedColor: insp.param("color", "#d8dde6")
            onAccepted: insp.setModel({ color: selectedColor.toString().slice(0, 7) })
        }
    }
}
