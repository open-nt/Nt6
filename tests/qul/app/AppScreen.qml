// MIT License - see LICENSE
import QtQuick 2.15

// The screen of the end-to-end test of ntqmltocpp: test_qul_app.cpp drives it on the headless platform.
Rectangle {
    id: root
    width: 320
    height: 240
    color: "#202830"

    property int counter: 0
    property string label: "Count: " + counter
    property int fromCpp: Counter.value
    property int tenTotal: 0
    signal bumped(int value)

    function bump(step: int): int {
        counter += step
        bumped(counter)
        return counter
    }

    Rectangle {
        id: box
        x: 20; y: 20
        width: 100; height: 60
        radius: 8
        color: mouse.pressed ? "orange" : "steelblue"
        border.width: 2
        border.color: "white"

        Text {
            anchors.centerIn: parent
            text: root.label
            color: "white"
            font.pixelSize: 14
        }

        MouseArea {
            id: mouse
            anchors.fill: parent
            onClicked: { root.bump(1); Counter.add(5) }
        }
        Behavior on x { NumberAnimation { duration: 200 } }
    }

    Column {
        id: bars
        x: 150; y: 20
        spacing: 4
        Repeater {
            model: 3
            Rectangle {
                width: 40 + index * 20
                height: 12
                color: Qt.rgba(0.2 * index, 0.8, 0.4, 1)
            }
        }
    }

    ListModel {
        id: fruit
        ListElement { name: "Apple"; cost: 2.45 }
        ListElement { name: "Orange"; cost: 3.25 }
    }

    Row {
        x: 20; y: 120
        spacing: 8
        Repeater {
            model: fruit
            Text { text: model.name + " $" + cost.toFixed(2); color: "yellow"; font.pixelSize: 12 }
        }
    }

    Scores { id: scores }

    Column {
        x: 20; y: 150
        Repeater {
            model: scores
            Rectangle { width: model.points; height: 10; color: "lime" }
        }
    }

    Timer {
        interval: 500; running: true; repeat: true
        onTriggered: { if (root.counter < 3) root.bump(1) }
    }

    Connections {
        target: Counter
        function onReachedTen(total) { root.tenTotal = total }
    }

    onBumped: function(v) { if (v > 1) box.x = 40 }

    states: [
        State { name: "big"; when: root.counter >= 2
            PropertyChanges { target: box; height: 80 }
        }
    ]

    Rectangle {
        id: bar
        y: 200; height: 10; width: 10; color: "red"
        NumberAnimation on width { from: 10; to: 300; duration: 1000; loops: Animation.Infinite }
    }
}
