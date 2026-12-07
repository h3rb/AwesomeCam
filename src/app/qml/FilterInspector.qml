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
    property real playhead: 0 // seconds; where "Make depth map" looks
    property bool wantDepth: false // a depth map was asked for here, and goes into the image when it is ready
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
    // A user shader names its settings with lines such as "// p1: Wave count" (p1 to p4, color, image).
    function shaderLabels(code) {
        const out = {}
        const re = /^[ \t]*\/\/[ \t]*(p[1-4]|color|image)[ \t]*:[ \t]*(.+?)[ \t]*$/gm
        let m
        while ((m = re.exec(code || "")) !== null) if (out[m[1]] === undefined) out[m[1]] = m[2].slice(0, 40)
        return out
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
    // The code editor for a user shader: the preview follows the code each time it compiles; Apply saves it.
    Dialog {
        id: shaderEditor
        objectName: "shaderEditor"
        parent: Overlay.overlay
        x: Math.max(0, (parent.width - width) / 2)
        y: Math.max(0, parent.height - height - 40)
        width: Math.min(900, parent.width - 40)
        height: Math.min(620, parent.height - 80)
        modal: false
        title: qsTr("Shader code")
        property string error: ""
        property var presets: []
        function edit(code) {
            presets = inspector.project.shaderPresets()
            codeArea.text = code
            error = inspector.project.checkShader(code)
            open()
        }
        Timer {
            id: checkTimer
            interval: 350
            onTriggered: {
                shaderEditor.error = inspector.project.checkShader(codeArea.text)
                if (shaderEditor.error === "") inspector.preview(inspector.withValue("code", codeArea.text))
            }
        }
        ColumnLayout {
            anchors.fill: parent
            spacing: 6
            RowLayout {
                Layout.fillWidth: true
                spacing: 6
                Label { text: qsTr("Start from:") }
                ComboBox {
                    id: presetBox
                    objectName: "shaderPresetBox"
                    Layout.preferredWidth: 300
                    model: shaderEditor.presets.map(p => p.name + "  (" + p.source + ")")
                    currentIndex: -1
                    displayText: currentIndex < 0 ? qsTr("a preset…") : currentText
                    onActivated: (i) => { codeArea.text = shaderEditor.presets[i].code }
                    ToolTip.visible: hovered
                    ToolTip.text: qsTr("Built-in examples, your saved presets, and shaders from extensions (a .glsl in a folder under plugins)")
                }
                ToolButton {
                    text: qsTr("Delete preset")
                    visible: presetBox.currentIndex >= 0 && shaderEditor.presets[presetBox.currentIndex].source === "Yours"
                    onClicked: {
                        inspector.project.removeShaderPreset(shaderEditor.presets[presetBox.currentIndex].path)
                        shaderEditor.presets = inspector.project.shaderPresets()
                        presetBox.currentIndex = -1
                    }
                }
                Item { Layout.fillWidth: true }
                TextField {
                    id: presetName
                    objectName: "shaderPresetName"
                    Layout.preferredWidth: 200
                    placeholderText: qsTr("Preset name")
                }
                Button {
                    objectName: "saveShaderPreset"
                    text: qsTr("Save as preset")
                    enabled: presetName.text.trim() !== "" && shaderEditor.error === ""
                    onClicked: {
                        const path = inspector.project.saveShaderPreset(presetName.text, codeArea.text)
                        shaderEditor.presets = inspector.project.shaderPresets()
                        savedNote.text = path !== "" ? qsTr("Saved to %1: every project can use it.").arg(path) : qsTr("Could not save the preset.")
                    }
                    ToolTip.visible: hovered
                    ToolTip.text: qsTr("Keep this shader in %1, where every project finds it").arg(inspector.project.userShadersFolder())
                }
            }
            ScrollView {
                Layout.fillWidth: true
                Layout.fillHeight: true
                TextArea {
                    id: codeArea
                    objectName: "shaderCode"
                    font.family: "Consolas"
                    font.pixelSize: 13
                    wrapMode: TextEdit.NoWrap
                    selectByMouse: true
                    tabStopDistance: 28
                    onTextChanged: checkTimer.restart()
                    ShaderHighlighter { document: codeArea.textDocument }
                }
            }
            Label {
                objectName: "shaderError"
                Layout.fillWidth: true
                Layout.maximumHeight: 90
                wrapMode: Text.Wrap
                elide: Text.ElideRight
                color: shaderEditor.error === "" ? "#4ade80" : "#f87171"
                text: shaderEditor.error === "" ? qsTr("Compiles. The preview shows it; Apply keeps it.") : shaderEditor.error.trim()
            }
            Label {
                id: savedNote
                Layout.fillWidth: true
                visible: text !== ""
                opacity: 0.7
                elide: Text.ElideMiddle
            }
            RowLayout {
                Layout.alignment: Qt.AlignRight
                Button {
                    text: qsTr("Cancel")
                    onClicked: { inspector.live(null); shaderEditor.close() }
                }
                Button {
                    objectName: "applyShader"
                    text: qsTr("Apply")
                    highlighted: true
                    onClicked: { inspector.commit(inspector.withValue("code", codeArea.text)); shaderEditor.close() }
                }
            }
        }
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
        // The setting names a user shader gives in its code, by param.
        readonly property var labels: {
            if (filter === null || type === null || filter.type !== "shader") return ({})
            let code = filter.code
            if (code === undefined) for (const p of type.params) if (p.name === "code") code = p.default
            return inspector.shaderLabels(code)
        }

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
        // Face effects follow faces found in the video under the clip.
        Button {
            objectName: "findFacesButton"
            visible: settings.type !== null && settings.type.group === "Face"
            enabled: inspector.project.facesAvailable && !inspector.project.findingFaces
            text: inspector.project.findingFaces ? qsTr("Finding faces… %1%").arg(inspector.project.facesProgress) : qsTr("Find faces")
            onClicked: inspector.project.run("faces.find", { from: inspector.clip.start, to: inspector.clip.start + inspector.clip.duration })
            ToolTip.visible: hovered
            ToolTip.text: inspector.project.facesAvailable
                          ? qsTr("Looks for faces in the video under this clip, on this computer, ten times a second. Run it again after moving the clip.")
                          : qsTr("This build cannot find faces (built without ONNX Runtime).")
        }
        Label {
            visible: settings.type !== null && settings.type.group === "Face" && inspector.project.facesMessage !== "" && !inspector.project.findingFaces
            text: inspector.project.facesMessage
            opacity: 0.7
            height: 32
            verticalAlignment: Text.AlignVCenter
        }
        // Depth of field: a depth map made on this computer from the frame under the playhead.
        Button {
            objectName: "getDepthModelButton"
            visible: settings.type !== null && settings.type.type === "depthblur" && !inspector.project.depthModelInstalled
            enabled: !inspector.project.depthBusy
            text: inspector.project.depthBusy ? qsTr("Downloading… %1%").arg(inspector.project.depthProgress) : qsTr("Get depth model (27 MB)")
            onClicked: inspector.project.run("depth.download", {})
            ToolTip.visible: hovered
            ToolTip.text: qsTr("Downloads Depth Anything V2 (small, Apache 2.0) once, to make depth maps from your video.")
        }
        Button {
            objectName: "makeDepthButton"
            visible: settings.type !== null && settings.type.type === "depthblur" && inspector.project.depthModelInstalled
            enabled: !inspector.project.depthBusy
            text: inspector.project.depthBusy ? qsTr("Making depth map…") : qsTr("Make depth map from this frame")
            onClicked: {
                inspector.wantDepth = true
                inspector.project.run("depth.make", { at: inspector.playhead })
            }
            ToolTip.visible: hovered
            ToolTip.text: qsTr("Guesses how far away everything is in the picture at the playhead, and uses it as this filter's depth image.")
        }
        Button {
            objectName: "makeDepthVideoButton"
            visible: settings.type !== null && settings.type.type === "depthblur" && inspector.project.depthModelInstalled
            enabled: !inspector.project.depthBusy
            text: inspector.project.depthBusy && inspector.project.depthProgress > 0 ? qsTr("Making depth video… %1%").arg(inspector.project.depthProgress)
                                                                                    : qsTr("Make depth video for this clip")
            onClicked: {
                inspector.wantDepth = true
                inspector.project.run("depth.make", { at: inspector.clip.start, to: inspector.clip.start + inspector.clip.duration, fps: 10 })
            }
            ToolTip.visible: hovered
            ToolTip.text: qsTr("For a moving shot: a depth map ten times a second over this filter clip, played along with it. It takes a while.")
        }
        Label {
            visible: settings.type !== null && settings.type.type === "depthblur" && inspector.project.depthMessage !== "" && !inspector.project.depthBusy
            text: inspector.project.depthMessage
            opacity: 0.7
            height: 32
            verticalAlignment: Text.AlignVCenter
        }
        Connections {
            target: inspector.project
            function onDepthChanged() {
                if (!inspector.wantDepth || inspector.project.depthBusy) return
                inspector.wantDepth = false
                if (inspector.project.depthPath !== "" && inspector.clip !== null && inspector.filters.length > inspector.current
                        && inspector.filters[inspector.current].type === "depthblur")
                    inspector.commit(inspector.withValue("image", inspector.project.depthPath))
            }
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
                readonly property string label: settings.labels[modelData.name] ?? modelData.label
                sourceComponent: modelData.kind === "choice" ? choice : modelData.kind === "color" ? colour
                               : modelData.kind === "code" ? codeParam : modelData.kind === "image" ? imageParam : number
                Component {
                    id: codeParam
                    Button {
                        objectName: "editShaderButton"
                        text: qsTr("Edit code…")
                        onClicked: shaderEditor.edit(param.value)
                        ToolTip.visible: hovered
                        ToolTip.text: param.modelData.tip
                    }
                }
                Component {
                    id: imageParam
                    RowLayout {
                        spacing: 4
                        Label { text: param.label }
                        Button {
                            objectName: "shaderImageButton"
                            text: param.value !== "" ? param.value.replace(/^.*[\\/]/, "") : qsTr("Choose…")
                            onClicked: imageDialog.open()
                            ToolTip.visible: hovered
                            ToolTip.text: param.modelData.tip + (param.value !== "" ? "\n" + param.value : "")
                            FileDialog {
                                id: imageDialog
                                title: param.label
                                nameFilters: [qsTr("Pictures and videos (*.png *.jpg *.jpeg *.bmp *.webp *.gif *.mp4 *.mov *.mkv *.webm *.avi *.m4v)"),
                                              qsTr("Pictures (*.png *.jpg *.jpeg *.bmp *.webp *.gif)")]
                                onAccepted: inspector.commit(inspector.withValue(param.modelData.name, decodeURIComponent(selectedFile.toString().replace(/^file:\/{2,3}/, ""))))
                            }
                        }
                        ToolButton {
                            visible: param.value !== ""
                            icon.source: Ui.icon("remove")
                            icon.color: Ui.iconColor
                            display: AbstractButton.IconOnly
                            text: qsTr("No picture")
                            onClicked: inspector.commit(inspector.withValue(param.modelData.name, ""))
                            ToolTip.visible: hovered
                            ToolTip.text: text
                        }
                    }
                }
                Component {
                    id: number
                    FilterSlider {
                        label: param.label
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
                        Label { text: param.label }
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
                        Label { text: param.label }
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
