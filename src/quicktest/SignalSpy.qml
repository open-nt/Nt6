// MIT License - see LICENSE
//
// SignalSpy of Nt Quick Test: counts the emissions of a signal of an object and keeps their arguments.
import QtQuick
import QtTest

Item {
    id: spy
    visible: false

    property var target: null
    property string signalName
    readonly property int count: qtest_count
    readonly property bool valid: qtest_connected !== null
    readonly property var signalArguments: qtest_arguments

    property int qtest_count: 0
    property var qtest_arguments: []
    property var qtest_connected: null
    property var qtest_connectedTarget: null

    function clear() {
        qtest_count = 0;
        qtest_arguments = [];
    }

    function wait(timeout) {
        var limit = timeout === undefined ? 5000 : timeout;
        var expected = qtest_count + 1;
        var waited = 0;
        while (qtest_count < expected && waited < limit) {
            QuickTestUtil.wait(20);
            waited += 20;
        }
        if (qtest_count < expected)
            throw new Error("Signal " + signalName + " emitted not within " + limit + " ms");
    }

    function qtest_record() {
        var args = [];
        for (var i = 0; i < arguments.length; ++i)
            args.push(arguments[i]);
        qtest_arguments = qtest_arguments.concat([args]);
        qtest_count = qtest_count + 1;
    }

    function qtest_reconnect() {
        if (qtest_connected !== null && qtest_connectedTarget) {
            qtest_connected.disconnect(qtest_record);
        }
        qtest_connected = null;
        qtest_connectedTarget = null;
        clear();
        if (!target || signalName.length === 0)
            return;
        var name = signalName;
        if (name.length > 2 && name.indexOf("on") === 0 && name.charAt(2) === name.charAt(2).toUpperCase())
            name = name.charAt(2).toLowerCase() + name.substring(3);
        var signal = target[name];
        if (!signal || typeof signal.connect !== "function") {
            console.warn("SignalSpy: no signal " + signalName);
            return;
        }
        signal.connect(qtest_record);
        qtest_connected = signal;
        qtest_connectedTarget = target;
    }

    onTargetChanged: qtest_reconnect()
    onSignalNameChanged: qtest_reconnect()
}
