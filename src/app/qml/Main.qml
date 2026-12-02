// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls

ApplicationWindow {
    width: 1280
    height: 720
    visible: true
    title: qsTr("CamAwesome %1").arg(appVersion)

    Label {
        anchors.centerIn: parent
        text: qsTr("CamAwesome %1").arg(appVersion)
    }
}
