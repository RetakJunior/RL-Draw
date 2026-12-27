// SPDX-License-Identifier: GPL-3.0-only
import QtQuick
Item {
    id: bar
    property int value
    property int minimum: 0
    property int maximum: 100
    property string unit: "%"
    property string name
    property color ink: "#92add4"
    signal edited(int next)
    implicitHeight: 48
    Accessible.name: name
    Accessible.role: Accessible.Slider
    Accessible.onIncreaseAction: edited(Math.min(maximum, value+1))
    Accessible.onDecreaseAction: edited(Math.max(minimum, value-1))
    Text {
        id: readout
        width: Math.min(65, bar.width * .23)
        anchors.verticalCenter: parent.verticalCenter
        text: bar.value + bar.unit
        horizontalAlignment: Text.AlignRight
        color: "#e2e3e7"
        font.pixelSize: 14
    }
    ActionButton {
        id: minus
        anchors.left: readout.right
        icon: "minus"
        hint: bar.name + " azalt"
        onClicked: bar.edited(Math.max(bar.minimum, bar.value-1))
    }
    Item {
        anchors.left: minus.right
        anchors.right: plus.left
        height: 48
        Rectangle {
            id: track
            anchors.centerIn: parent
            width: parent.width-24
            height: 7
            radius: 4
            color: "#242427"
            Rectangle {
                width: parent.width * (bar.value-bar.minimum)/(bar.maximum-bar.minimum)
                height: parent.height
                radius: 4
                color: bar.ink
                Rectangle {
                    anchors.verticalCenter: parent.verticalCenter
                    x: parent.width - width/2
                    width: 23
                    height: width
                    radius: width/2
                    color: "#f1f1f4"
                    border.color: "#99999e"
                }
            }
        }
        MouseArea {
            anchors.fill: parent
            preventStealing: true
            function adjust(pos) {
                const f = Math.max(0, Math.min(1,(pos - track.x)/track.width))
                bar.edited(Math.round(bar.minimum + f * (bar.maximum-bar.minimum)))
            }
            onPressed: mouse => adjust(mouse.x)
            onPositionChanged: mouse => { if (pressed) adjust(mouse.x) }
        }
    }
    ActionButton {
        id: plus
        anchors.right: parent.right
        icon: "plus"
        hint: bar.name + " artır"
        onClicked: bar.edited(Math.min(bar.maximum,bar.value+1))
    }
}
