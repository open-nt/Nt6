import QtQuick
import QtTest

Item {
    width: 200; height: 200

    Rectangle {
        id: button
        objectName: "button"
        width: 100; height: 40
        property int clicks: 0
        signal tapped(int count)
        MouseArea {
            anchors.fill: parent
            onClicked: { button.clicks += 1; button.tapped(button.clicks) }
        }
    }

    TextInput { id: input; y: 50; width: 100; height: 20; focus: true }

    SignalSpy { id: spy; target: button; signalName: "tapped" }

    Component { id: boxComponent; Rectangle { width: 10; height: 10 } }

    TestCase {
        name: "Basics"
        when: windowShown
        property int inits: 0

        function init() { inits += 1 }

        function test_compare() {
            compare(1 + 1, 2)
            compare("a" + "b", "ab")
            compare([1, 2, [3]], [1, 2, [3]])
            compare({ x: 1, y: "two" }, { x: 1, y: "two" })
            fuzzyCompare(0.1 + 0.2, 0.3, 1e-9)
            verify(true)
            verify(inits > 0)
        }

        function test_rows_data() {
            return [ { tag: "one", value: 1, square: 1 }, { tag: "three", value: 3, square: 9 } ]
        }

        function test_rows(data) { compare(data.value * data.value, data.square) }

        function test_mouseAndSpy() {
            spy.clear()
            mouseClick(button)
            mouseClick(button, 10, 10)
            compare(button.clicks, 2)
            compare(spy.count, 2)
            compare(spy.signalArguments[1][0], 2)
            compare(findChild(parent, "button"), button)
        }

        function test_keys() {
            input.forceActiveFocus()
            keyClick(Qt.Key_A)
            keyClick("b")
            compare(input.text, "ab")
        }

        function test_tryCompare() {
            var t = Qt.createQmlObject("import QtQml; Timer { interval: 50; running: true; property bool done: false; onTriggered: done = true }", parent)
            tryCompare(t, "done", true, 2000)
            t.destroy()
        }

        function test_temporaryObject() {
            var box = createTemporaryObject(boxComponent, parent, { width: 33 })
            verify(box !== null)
            compare(box.width, 33)
        }

        function test_expectFail() {
            expectFail("", "two is not three")
            compare(2, 3)
        }

        function test_skip() {
            skip("not on this platform")
            fail("not reached")
        }
    }
}
