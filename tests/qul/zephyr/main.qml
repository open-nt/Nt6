// MIT License - see LICENSE
import QtQuick 2.15

// A screen that exercises the runtime: bindings, a touch area, a positioner with a repeater, a timer and an
// animation.
Rectangle {
    id: root
    width: 720
    height: 1280
    color: "#202830"

    property int ticks: 0

    Text {
        anchors.horizontalCenter: parent.horizontalCenter
        y: 80
        text: "Nt Quick Ultralite"
        color: "white"
        font.pixelSize: 48
    }

    Rectangle {
        id: button
        anchors.centerIn: parent
        width: 360
        height: 160
        radius: 24
        color: touch.pressed ? "orange" : "steelblue"

        Text {
            anchors.centerIn: parent
            text: "Ticks: " + root.ticks
            color: "white"
            font.pixelSize: 40
        }

        MouseArea {
            id: touch
            anchors.fill: parent
            onClicked: root.ticks = 0
        }
    }

    Column {
        x: 60
        y: 900
        spacing: 16
        Repeater {
            model: 4
            Rectangle {
                width: 150 + index * 120
                height: 40
                radius: 8
                color: Qt.rgba(0.2 * index, 0.8, 0.4, 1)
            }
        }
    }

    Rectangle {
        id: bar
        y: 1220
        height: 20
        width: 20
        color: "red"
        NumberAnimation on width { from: 20; to: 700; duration: 2000; loops: Animation.Infinite }
    }

    Timer {
        interval: 100
        running: true
        repeat: true
        onTriggered: root.ticks += 1
    }
}
