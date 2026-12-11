// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs
import CanAwesome

// Add your own plugins: from a .zip file, a folder or a GitHub link. Whatever the source, the plugin is
// checked in the sandbox and shown here first; Install copies its two files into the plugins folder.
// The plugins you added are listed below, each with Remove. Every step is a plugins.* command.
Dialog {
    id: dlg
    objectName: "pluginDialog"
    required property ProjectController project
    property var localPath: function (url) { return url.toString() }
    title: qsTr("Plugins")
    modal: true
    standardButtons: Dialog.Close
    width: Math.min(640, parent !== null ? parent.width - 80 : 640)
    anchors.centerIn: parent
    Overlay.modal: Rectangle { color: "#99000000" }

    property var mine: []         // plugins.list, the user's own
    property var review: null     // plugins.inspect of the chosen plugin
    property var source: ({})     // the arguments that picked it, for plugins.install
    property string message: ""
    property bool fetching: false
    property int received: 0

    function refresh() {
        const all = project.run("plugins.list")
        mine = all !== undefined && all !== null ? all.filter(x => !x.builtin) : []
    }
    function choose(args) {
        message = ""
        const r = project.run("plugins.inspect", args)
        if (r === undefined || r === null) {
            review = null
            message = project.error
            return
        }
        source = args
        review = r
        nameField.text = r.name
    }
    function install() {
        const args = Object.assign({}, source, { name: review.name })
        const r = project.run("plugins.install", args)
        if (r === undefined || r === null) {
            message = project.error
            return
        }
        message = r.replaced ? qsTr("Updated %1 to version %2.").arg(r.title).arg(r.version)
                             : qsTr("Added %1. Find it under Plugins on the toolbar.").arg(r.title)
        review = null
        refresh()
    }
    function fetch() {
        message = ""
        review = null
        const started = project.run("plugins.fetch", { url: linkField.text })
        if (started === undefined || started === null) {
            message = project.error
            return
        }
        fetching = true
        received = 0
        fetchTimer.start()
    }

    onOpened: { refresh(); review = null; message = "" }

    // The name it installs under, checked again a moment after each edit (a built-in name is refused, an
    // existing one replaced; anything but letters, digits, - and _ becomes -).
    Timer {
        id: nameTimer
        interval: 300
        onTriggered: {
            if (dlg.review === null || nameField.text.trim() === "") return
            const r = dlg.project.run("plugins.inspect", Object.assign({}, dlg.source, { name: nameField.text.trim() }))
            if (r === undefined || r === null) {
                dlg.message = dlg.project.error
            } else {
                dlg.message = ""
                dlg.review = r
            }
        }
    }

    Timer {
        id: fetchTimer
        interval: 200
        repeat: true
        onTriggered: {
            const s = dlg.project.run("plugins.fetch-status")
            if (s === undefined || s === null) return
            dlg.received = s.received
            if (s.running) return
            stop()
            dlg.fetching = false
            if (s.error !== "") dlg.message = s.error
            else dlg.choose({ folder: s.folder, name: s.name })
        }
    }

    FileDialog {
        id: zipDialog
        title: qsTr("Choose a plugin's .zip file")
        nameFilters: [qsTr("Zip files (*.zip)")]
        onAccepted: dlg.choose({ file: dlg.localPath(selectedFile) })
    }
    FolderDialog {
        id: folderDialog
        title: qsTr("Choose a plugin folder (with manifest.json and main.js)")
        onAccepted: dlg.choose({ folder: dlg.localPath(selectedFolder) })
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 10

        Label { text: qsTr("Add a plugin"); font.bold: true }
        RowLayout {
            Button { text: qsTr("From a .zip file…"); objectName: "pluginZipButton"; onClicked: zipDialog.open() }
            Button { text: qsTr("From a folder…"); objectName: "pluginFolderButton"; onClicked: folderDialog.open() }
        }
        RowLayout {
            TextField {
                id: linkField
                objectName: "pluginLinkField"
                Layout.fillWidth: true
                placeholderText: qsTr("GitHub link, such as https://github.com/owner/repo or owner/repo")
                enabled: !dlg.fetching
                onAccepted: if (text.trim() !== "") dlg.fetch()
            }
            Button {
                text: dlg.fetching ? qsTr("Stop") : qsTr("Get")
                objectName: "pluginFetchButton"
                enabled: dlg.fetching || linkField.text.trim() !== ""
                onClicked: dlg.fetching ? dlg.project.run("plugins.fetch-cancel") : dlg.fetch()
            }
        }
        Label {
            visible: dlg.fetching
            text: qsTr("Downloading from GitHub… %1 KB").arg(Math.round(dlg.received / 1024))
        }
        Label {
            objectName: "pluginMessage"
            visible: dlg.message !== ""
            text: dlg.message
            wrapMode: Text.Wrap
            Layout.fillWidth: true
        }

        // The chosen plugin, checked but not yet installed.
        Frame {
            visible: dlg.review !== null
            Layout.fillWidth: true
            ColumnLayout {
                anchors.fill: parent
                spacing: 6
                Label {
                    text: dlg.review !== null ? qsTr("%1  version %2").arg(dlg.review.title).arg(dlg.review.version) : ""
                    font.bold: true
                }
                Label {
                    visible: dlg.review !== null && dlg.review.description !== ""
                    text: dlg.review !== null ? dlg.review.description : ""
                    wrapMode: Text.Wrap
                    Layout.fillWidth: true
                }
                Label {
                    visible: dlg.review !== null && dlg.review.params.length > 0
                    text: dlg.review !== null ? qsTr("Settings: %1").arg(dlg.review.params.map(p => p.name).join(", ")) : ""
                    wrapMode: Text.Wrap
                    Layout.fillWidth: true
                }
                Label {
                    text: qsTr("It runs in the sandbox: it cannot read or write files, use the network or see anything but its own settings and the time.")
                    wrapMode: Text.Wrap
                    opacity: 0.75
                    Layout.fillWidth: true
                }
                RowLayout {
                    Layout.fillWidth: true
                    Label { text: qsTr("Name") }
                    TextField {
                        id: nameField
                        objectName: "pluginNameField"
                        Layout.fillWidth: true
                        onTextEdited: nameTimer.restart()
                    }
                    Label {
                        visible: dlg.review !== null && nameField.text.trim() !== dlg.review.name
                        text: dlg.review !== null ? qsTr("installs as %1").arg(dlg.review.name) : ""
                        opacity: 0.75
                    }
                }
                Label {
                    visible: dlg.review !== null && (dlg.review.builtin || dlg.review.installed)
                    text: dlg.review === null ? ""
                          : dlg.review.builtin ? qsTr("A built-in plugin is called %1: give this one another name above.").arg(dlg.review.name)
                          : qsTr("Replaces the %1 you added before (version %2).").arg(dlg.review.name).arg(dlg.review.installedVersion)
                    wrapMode: Text.Wrap
                    Layout.fillWidth: true
                }
                RowLayout {
                    Button {
                        text: dlg.review !== null && dlg.review.installed ? qsTr("Replace") : qsTr("Install")
                        objectName: "pluginInstallButton"
                        highlighted: true
                        enabled: dlg.review !== null && !dlg.review.builtin && !nameTimer.running && nameField.text.trim() !== ""
                        onClicked: dlg.install()
                    }
                    Button { text: qsTr("Cancel"); onClicked: dlg.review = null }
                }
            }
        }

        Label { text: qsTr("Plugins you added"); font.bold: true }
        Label {
            visible: dlg.mine.length === 0
            text: qsTr("None yet. The built-in ones are under Annotate.")
            opacity: 0.75
        }
        Repeater {
            model: dlg.mine
            delegate: RowLayout {
                required property var modelData
                Layout.fillWidth: true
                Label {
                    text: modelData.version !== "" ? qsTr("%1  %2").arg(modelData.title).arg(modelData.version) : modelData.title
                    Layout.fillWidth: true
                    elide: Text.ElideRight
                }
                Button {
                    text: qsTr("Remove")
                    onClicked: {
                        const r = dlg.project.run("plugins.remove", { name: modelData.name })
                        if (r === undefined || r === null) dlg.message = dlg.project.error
                        else dlg.message = qsTr("Removed %1. Clips that used it draw nothing until it is added again.").arg(modelData.title)
                        dlg.refresh()
                    }
                }
            }
        }
    }
}
