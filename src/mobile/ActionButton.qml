// SPDX-License-Identifier: GPL-3.0-only
import QtQuick

Rectangle {
    id: control
    property string icon
    property string label
    property string hint: label
    property bool active: false
    property bool round: false
    property bool solid: false
    property bool small: false
    signal clicked()
    implicitWidth: label.length > 0 ? Math.max(48, content.width + 24) : 48
    implicitHeight: 48
    radius: round ? height/2 : 10
    opacity: enabled ? 1 : .36
    color: hit.pressed ? "#7187aa" : active ? "#5e6f91" : solid ? "#434345" : "transparent"
    Behavior on color { ColorAnimation { duration: 95 } }
    border.width: active ? 1 : 0
    border.color: "#a0b8e0"
    Accessible.role: Accessible.Button
    Accessible.name: hint
    Accessible.onPressAction: clicked()
    Row {
        id: content
        anchors.centerIn: parent
        spacing: 8
        Image {
            width: small ? 20 : 24
            height: width
            sourceSize.width: width * Screen.devicePixelRatio
            sourceSize.height: height * Screen.devicePixelRatio
            anchors.verticalCenter: parent.verticalCenter
            visible: control.icon.length > 0
            source: visible ? "qrc:/icons/" + control.icon + ".svg" : ""
        }
        Text {
            visible: text.length > 0
            text: control.label
            anchors.verticalCenter: parent.verticalCenter
            color: "#f0f1f4"
            font.pixelSize: control.small ? 13 : 15
            font.weight: Font.Medium
        }
    }
    MouseArea {
        id: hit
        anchors.fill: parent
        onClicked: control.clicked()
    }
}
