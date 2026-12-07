// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs

// The inspector for a filter clip (core/Filters.hpp): what it applies to, its fade, its filters in order (each a
// chip; the chosen one's settings below), and buttons to add a filter, start from a preset, reorder and remove.
// Sliders show their effect on the preview while they move (`live`) and become one undo step when let go.
ColumnLayout {
    id: inspector
    objectName: "filterInspector"
    // The selected filter clip ({id, params: {scope, filters, fade, name}, ...}), or null.
    property var clip: null
    property var project
    property var types: []    // project.filterTypes
    property var presets: []  // project.filterPresets
    // The filter clips as the preview should show them while a slider moves, or null when they are as saved.
    signal live(var filters)
    property int current: 0   // the filter whose settings show
    spacing: 4

    readonly property var filters: clip !== null && clip.params.filters !== undefined ? clip.params.filters : []
    onClipChanged: if (current >= filters.length) current = Math.max(0, filters.length - 1)

    function typeOf(name) {
        for (const t of types) if (t.type === name) return t
        return null
    }
    function copy(v) { return JSON.parse(JSON.stringify(v)) }
    // Saves a new list of filters (one undo step).
    function commit(list) {
        inspector.live(null)
        project.run("filter.set", { clip: clip.id, filters: list })
    }
    // Shows a changed setting on the preview without saving it.
    function preview(list) {
        const all = copy(project.filters)
        for (const f of all) if (f.id === clip.id) f.params.filters = list
        inspector.live(all)
    }
    function withValue(name, value) {
        const list = copy(filters)
        list[current][name] = value
        return list
    }
    function addFilter(type) {
        const list = copy(filters)
        list.push({ type: type })
        commit(list)
        current = list.length - 1
    }
    function usePreset(p) {
        project.run("filter.set", { clip: clip.id, scope: p.scope, filters: p.filters, name: p.name })
        current = 0
    }
    function groups() {
        const out = []
        for (const t of types) if (out.indexOf(t.group) < 0) out.push(t.group)
        return out
    }

    // What it applies to, its fade, its name.
    RowLayout {
        spacing: 6
        Label { text: qsTr("Applies to"); leftPadding: 6 }
        ComboBox {
            objectName: "filterScope"
            implicitWidth: 260
            textRole: "label"
            valueRole: "value"
            model: [
                { value: "below", label: qsTr("Everything below this track") },
                { value: "above", label: qsTr("Everything above this track") },
                { value: "layer", label: qsTr("Only the video track below") },
                { value: "frame", label: qsTr("The whole finished frame") }
            ]
            currentIndex: {
                const s = inspector.clip !== null ? inspector.clip.params.scope : "below"
                return Math.max(0, ["below", "above", "layer", "frame"].indexOf(s))
            }
            onActivated: project.run("filter.set", { clip: inspector.clip.id, scope: currentValue })
            ToolTip.visible: hovered
            ToolTip.text: qsTr("Below: every track under the filter track (an adjustment layer). Above: every track over it, "
                               + "callouts included. Video track below: only that one picture. Whole frame: everything, "
                               + "captions too. Move the filter track up or down on the timeline to choose what is below it.")
        }
        Label { text: qsTr("Fade") }
        SpinBox {
            objectName: "filterFade"
            from: 0
            to: 100
            stepSize: 1
            editable: true
            value: inspector.clip !== null ? Math.round((inspector.clip.params.fade || 0) * 10) : 0
            textFromValue: (v) => (v / 10).toFixed(1) + " s"
            valueFromText: (t) => Math.round(parseFloat(t) * 10)
            onValueModified: project.run("filter.set", { clip: inspector.clip.id, fade: value / 10 })
            ToolTip.visible: hovered
            ToolTip.text: qsTr("Seconds to fade the filters in at the clip's start and out at its end (0: they cut in and out)")
        }
        ToolButton {
            objectName: "filterPresetButton"
            icon.source: Ui.icon("presets")
            icon.color: Ui.iconColor
            display: AbstractButton.TextBesideIcon
            text: qsTr("Presets")
            onClicked: presetMenu.popup()
            ToolTip.visible: hovered
            ToolTip.text: qsTr("Replace this clip's filters with a ready-made look (one undo step; Undo brings yours back)")
            Menu {
                id: presetMenu
                Menu {
                    id: looksSub
                    title: qsTr("Looks")
                    Instantiator {
                        model: inspector.presets.filter(p => p.group !== "Particles")
                        delegate: MenuItem {
                            required property var modelData
                            text: modelData.name
                            ToolTip.visible: hovered
                            ToolTip.text: modelData.tip
                            ToolTip.delay: 300
                            onTriggered: inspector.usePreset(modelData)
                        }
                        onObjectAdded: (index, object) => looksSub.insertItem(index, object)
                        onObjectRemoved: (index, object) => looksSub.removeItem(object)
                    }
                }
                Menu {
                    id: particlesSub
                    title: qsTr("Particles")
                    Instantiator {
                        model: inspector.presets.filter(p => p.group === "Particles")
                        delegate: MenuItem {
                            required property var modelData
                            text: modelData.name
                            ToolTip.visible: hovered
                            ToolTip.text: modelData.tip
                            ToolTip.delay: 300
                            onTriggered: inspector.usePreset(modelData)
                        }
                        onObjectAdded: (index, object) => particlesSub.insertItem(index, object)
                        onObjectRemoved: (index, object) => particlesSub.removeItem(object)
                    }
                }
            }
        }
    }

    // The filters, in the order they run: click one to change it.
    Flow {
        Layout.fillWidth: true
        spacing: 4
        Label {
            height: 32
            verticalAlignment: Text.AlignVCenter
            leftPadding: 6
            text: inspector.filters.length > 0 ? qsTr("Filters, in order:") : qsTr("No filters yet: add one, or start from a preset.")
            opacity: 0.7
        }
        Repeater {
            model: inspector.filters
            delegate: Button {
                required property var modelData
                required property int index
                objectName: "filterChip"
                checkable: true
                checked: index === inspector.current
                flat: !checked
                text: {
                    const t = inspector.typeOf(modelData.type)
                    return (index + 1) + ". " + (t !== null ? t.label : modelData.type) + ((modelData.mix ?? 1) < 1 ? " " + Math.round(modelData.mix * 100) + "%" : "")
                }
                onClicked: inspector.current = index
                ToolTip.visible: hovered
                ToolTip.text: {
                    const t = inspector.typeOf(modelData.type)
                    return (t !== null ? t.tip : "") + "\n" + qsTr("Click to change its settings.")
                }
            }
        }
        ToolButton {
            objectName: "addFilterButton"
            icon.source: Ui.icon("add")
            icon.color: Ui.iconColor
            display: AbstractButton.TextBesideIcon
            text: qsTr("Add filter")
            onClicked: addMenu.popup()
            ToolTip.visible: hovered
            ToolTip.text: qsTr("Add a filter after the others: it changes what they leave")
            Menu {
                id: addMenu
                Instantiator {
                    model: inspector.groups()
                    delegate: Menu {
                        id: groupMenu
                        required property string modelData
                        title: modelData
                        Instantiator {
                            model: inspector.types.filter(t => t.group === groupMenu.modelData)
                            delegate: MenuItem {
                                required property var modelData
                                text: modelData.label
                                ToolTip.visible: hovered
                                ToolTip.text: modelData.tip
                                ToolTip.delay: 300
                                onTriggered: inspector.addFilter(modelData.type)
                            }
                            onObjectAdded: (index, object) => groupMenu.insertItem(index, object)
                            onObjectRemoved: (index, object) => groupMenu.removeItem(object)
                        }
                    }
                    onObjectAdded: (index, object) => addMenu.insertMenu(index, object)
                    onObjectRemoved: (index, object) => addMenu.removeMenu(object)
                }
            }
        }
    }

    // The chosen filter's settings.
    Flow {
        id: settings
        objectName: "filterSettings"
        Layout.fillWidth: true
        spacing: 6
        visible: inspector.filters.length > 0
        readonly property var filter: inspector.current < inspector.filters.length ? inspector.filters[inspector.current] : null
        readonly property var type: filter !== null ? inspector.typeOf(filter.type) : null

        ToolButton {
            icon.source: Ui.icon("move-left")
            icon.color: enabled ? Ui.iconColor : Ui.iconDisabledColor
            display: AbstractButton.IconOnly
            text: qsTr("Run earlier")
            enabled: inspector.current > 0
            onClicked: {
                const list = inspector.copy(inspector.filters)
                const i = inspector.current
                list.splice(i - 1, 0, list.splice(i, 1)[0])
                inspector.commit(list)
                inspector.current = i - 1
            }
            ToolTip.visible: hovered
            ToolTip.text: qsTr("Run this filter before the one to its left")
        }
        ToolButton {
            icon.source: Ui.icon("move-right")
            icon.color: enabled ? Ui.iconColor : Ui.iconDisabledColor
            display: AbstractButton.IconOnly
            text: qsTr("Run later")
            enabled: inspector.current < inspector.filters.length - 1
            onClicked: {
                const list = inspector.copy(inspector.filters)
                const i = inspector.current
                list.splice(i + 1, 0, list.splice(i, 1)[0])
                inspector.commit(list)
                inspector.current = i + 1
            }
            ToolTip.visible: hovered
            ToolTip.text: qsTr("Run this filter after the one to its right")
        }
        ToolButton {
            objectName: "removeFilterButton"
            icon.source: Ui.icon("remove")
            icon.color: Ui.iconColor
            display: AbstractButton.IconOnly
            text: qsTr("Remove filter")
            onClicked: {
                const list = inspector.copy(inspector.filters)
                list.splice(inspector.current, 1)
                inspector.commit(list)
                inspector.current = Math.max(0, Math.min(inspector.current, list.length - 1))
            }
            ToolTip.visible: hovered
            ToolTip.text: qsTr("Take this filter out of the clip")
        }
        ToolButton {
            icon.source: Ui.icon("refresh")
            icon.color: Ui.iconColor
            display: AbstractButton.IconOnly
            text: qsTr("Reset settings")
            onClicked: {
                const list = inspector.copy(inspector.filters)
                list[inspector.current] = { type: list[inspector.current].type }
                inspector.commit(list)
            }
            ToolTip.visible: hovered
            ToolTip.text: qsTr("Put this filter's settings back to their defaults")
        }
        // Strength: the filter blended with what it was given.
        FilterSlider {
            label: qsTr("Strength")
            tip: qsTr("How much of the filter shows: 100% is all of it, lower blends it with the picture before it")
            from: 0
            to: 1
            value: settings.filter !== null ? (settings.filter.mix ?? 1) : 1
            percent: true
            onMoving: (v) => inspector.preview(inspector.withValue("mix", v))
            onMoved: (v) => inspector.commit(inspector.withValue("mix", v))
        }
        Repeater {
            model: settings.type !== null ? settings.type.params : []
            delegate: Loader {
                id: param
                required property var modelData
                readonly property var value: settings.filter !== null && settings.filter[modelData.name] !== undefined ? settings.filter[modelData.name] : modelData.default
                sourceComponent: modelData.kind === "choice" ? choice : modelData.kind === "color" ? colour : number
                Component {
                    id: number
                    FilterSlider {
                        label: param.modelData.label
                        tip: param.modelData.tip
                        from: param.modelData.min
                        to: param.modelData.max
                        value: param.value
                        onMoving: (v) => inspector.preview(inspector.withValue(param.modelData.name, v))
                        onMoved: (v) => inspector.commit(inspector.withValue(param.modelData.name, v))
                    }
                }
                Component {
                    id: choice
                    RowLayout {
                        spacing: 4
                        Label { text: param.modelData.label }
                        ComboBox {
                            implicitWidth: Math.max(120, implicitContentWidth + 40)
                            model: param.modelData.choices
                            currentIndex: Math.round(param.value)
                            onActivated: (i) => inspector.commit(inspector.withValue(param.modelData.name, i))
                            ToolTip.visible: hovered
                            ToolTip.text: param.modelData.tip
                        }
                    }
                }
                Component {
                    id: colour
                    RowLayout {
                        spacing: 4
                        Label { text: param.modelData.label }
                        Button {
                            implicitWidth: 44
                            implicitHeight: 28
                            background: Rectangle { color: param.value; radius: 4; border.color: "#a1a1aa"; border.width: 1 }
                            onClicked: colourDialog.open()
                            ToolTip.visible: hovered
                            ToolTip.text: param.modelData.tip + " " + qsTr("(%1; click to choose)").arg(param.value)
                            ColorDialog {
                                id: colourDialog
                                selectedColor: param.value
                                onAccepted: inspector.commit(inspector.withValue(param.modelData.name, selectedColor.toString().slice(0, 7)))
                            }
                        }
                    }
                }
            }
        }
    }
}
