// MIT License - see LICENSE
//
// TestCase of Nt Quick Test: the test functions of a QML test are the functions of a TestCase whose names start
// with test_. The run itself, the comparisons and the waiting are written here, in QML; QuickTestUtil, in C++,
// lists the functions, reports the results and sends the events.
import QtQuick
import QtTest

Item {
    id: testCase
    visible: false

    property string name
    property bool when: true
    property bool completed: false
    property bool running: false
    property bool optional: false
    property bool windowShown: QuickTestUtil.windowShown
    // Marks the object as a TestCase for the runner, which finds the test cases of a document by it.
    readonly property bool qtest_isTestCase: true

    // The function being run, its data tag, and an expected failure that applies to it.
    property string qtest_function
    property string qtest_tag
    property var qtest_expectedFailure: null
    property var qtest_temporaryObjects: []

    function qtest_label() {
        return (name.length > 0 ? name : "TestCase") + "::" + qtest_function + "(" + qtest_tag + ")";
    }

    // Ends the test function with a failure, or with the expected failure set by expectFail().
    function qtest_fail(message) {
        var expected = qtest_expectedFailure;
        if (expected !== null && (expected.tag === "" || expected.tag === qtest_tag)) {
            QuickTestUtil.expectedFailure(qtest_label(), expected.comment + " (" + message + ")");
            qtest_expectedFailure = null;
            if (expected.mode === "continue")
                return;
            throw new Error("QtQuickTest::xfail");
        }
        QuickTestUtil.fail(qtest_label(), message);
        throw new Error("QtQuickTest::fail");
    }

    function qtest_passCheck() {
        var expected = qtest_expectedFailure;
        if (expected !== null && (expected.tag === "" || expected.tag === qtest_tag)) {
            qtest_expectedFailure = null;
            QuickTestUtil.fail(qtest_label(), "XPASS: " + expected.comment);
            throw new Error("QtQuickTest::fail");
        }
    }

    function qtest_describe(value) {
        if (value === undefined)
            return "undefined";
        if (value === null)
            return "null";
        if (typeof value === "string")
            return "\"" + value + "\"";
        if (Array.isArray(value)) {
            var parts = [];
            for (var i = 0; i < value.length; ++i)
                parts.push(qtest_describe(value[i]));
            return "[" + parts.join(",") + "]";
        }
        return String(value);
    }

    function qtest_compareInternal(actual, expected) {
        if (actual === expected)
            return true;
        if (typeof actual === "number" && typeof expected === "number")
            return isNaN(actual) && isNaN(expected);
        if (actual === null || expected === null || actual === undefined || expected === undefined)
            return false;
        if (Array.isArray(actual) || Array.isArray(expected)) {
            if (!Array.isArray(actual) || !Array.isArray(expected) || actual.length !== expected.length)
                return false;
            for (var i = 0; i < actual.length; ++i)
                if (!qtest_compareInternal(actual[i], expected[i]))
                    return false;
            return true;
        }
        if (typeof actual === "object" && typeof expected === "object") {
            if (actual instanceof Date && expected instanceof Date)
                return actual.getTime() === expected.getTime();
            if (QuickTestUtil.isQObject(actual) || QuickTestUtil.isQObject(expected))
                return QuickTestUtil.sameValue(actual, expected);
            var keys = Object.keys(expected);
            if (Object.keys(actual).length !== keys.length)
                return false;
            for (var k = 0; k < keys.length; ++k)
                if (!qtest_compareInternal(actual[keys[k]], expected[keys[k]]))
                    return false;
            return true;
        }
        return QuickTestUtil.sameValue(actual, expected);
    }

    function compare(actual, expected, message) {
        if (qtest_compareInternal(actual, expected)) {
            qtest_passCheck();
            return;
        }
        qtest_fail((message ? message : "Compared values are not the same") + "\n   Actual   (): " +
                   qtest_describe(actual) + "\n   Expected (): " + qtest_describe(expected));
    }

    function fuzzyCompare(actual, expected, delta, message) {
        if (Math.abs(actual - expected) <= delta) {
            qtest_passCheck();
            return;
        }
        qtest_fail((message ? message : "Compared values are not the same in fuzzy compare") + "\n   Actual   (): " +
                   qtest_describe(actual) + "\n   Expected (): " + qtest_describe(expected));
    }

    function verify(condition, message) {
        if (condition) {
            qtest_passCheck();
            return;
        }
        qtest_fail(message ? message : "'verify()' returned FALSE.");
    }

    function fail(message) { qtest_fail(message ? message : "failed"); }

    function skip(message) {
        QuickTestUtil.skip(qtest_label(), message ? message : "");
        throw new Error("QtQuickTest::skip");
    }

    function expectFail(tag, comment) {
        qtest_expectedFailure = { tag: tag, comment: comment, mode: "abort" };
    }

    function expectFailContinue(tag, comment) {
        qtest_expectedFailure = { tag: tag, comment: comment, mode: "continue" };
    }

    function tryCompare(obj, property, expected, timeout, message) {
        var limit = timeout === undefined ? 5000 : timeout;
        var waited = 0;
        while (!qtest_compareInternal(obj[property], expected) && waited < limit) {
            QuickTestUtil.wait(20);
            waited += 20;
        }
        compare(obj[property], expected,
                message ? message : "property " + property + " did not become " + qtest_describe(expected));
    }

    function tryVerify(expressionFunction, timeout, message) {
        var limit = timeout === undefined ? 5000 : timeout;
        var waited = 0;
        while (!expressionFunction() && waited < limit) {
            QuickTestUtil.wait(20);
            waited += 20;
        }
        verify(expressionFunction(), message ? message : "tryVerify() timed out");
    }

    function wait(ms) { QuickTestUtil.wait(ms === undefined ? 0 : ms); }
    function sleep(ms) { QuickTestUtil.sleep(ms); }
    function waitForRendering(item, timeout) { QuickTestUtil.wait(16); return true; }
    function waitForItemPolished(item, timeout) {
        return QuickTestUtil.waitForItemPolished(item, timeout === undefined ? 5000 : timeout);
    }
    function isPolishScheduled(item) { return QuickTestUtil.isPolishScheduled(item); }
    function warn(message) { QuickTestUtil.warn(qtest_label(), message); }
    function ignoreWarning(message) { QuickTestUtil.ignoreWarning(message); }
    function failOnWarning(message) { QuickTestUtil.failOnWarning(message); }
    function findChild(parent, objectName) { return QuickTestUtil.findChild(parent, objectName); }
    function grabImage(item) { return QuickTestUtil.grabImage(item); }

    function createTemporaryObject(component, parent, properties) {
        if (!component)
            return null;
        var object = properties === undefined ? component.createObject(parent)
                                              : component.createObject(parent, properties);
        if (object)
            qtest_temporaryObjects.push(object);
        return object;
    }

    function createTemporaryQmlObject(qml, parent, filePath) {
        var object = Qt.createQmlObject(qml, parent, filePath === undefined ? "" : filePath);
        if (object)
            qtest_temporaryObjects.push(object);
        return object;
    }

    function qtest_destroyTemporaryObjects() {
        var objects = qtest_temporaryObjects;
        qtest_temporaryObjects = [];
        for (var i = 0; i < objects.length; ++i)
            if (objects[i])
                objects[i].destroy();
        QuickTestUtil.wait(0);
    }

    // Events, with the item's coordinates; an x or y not given is the centre of the item.
    function qtest_number(value, fallback) { return value === undefined || value === null ? fallback : value; }
    function qtest_mouse(action, item, x, y, button, modifiers, delay) {
        QuickTestUtil.mouseEvent(action, item, qtest_number(x, -1), qtest_number(y, -1),
                                 qtest_number(button, Qt.LeftButton), qtest_number(modifiers, Qt.NoModifier),
                                 qtest_number(delay, -1));
    }
    function mousePress(item, x, y, button, modifiers, delay) { qtest_mouse("press", item, x, y, button, modifiers, delay); }
    function mouseRelease(item, x, y, button, modifiers, delay) {
        qtest_mouse("release", item, x, y, button, modifiers, delay);
    }
    function mouseClick(item, x, y, button, modifiers, delay) { qtest_mouse("click", item, x, y, button, modifiers, delay); }
    function mouseDoubleClickSequence(item, x, y, button, modifiers, delay) {
        qtest_mouse("doubleclick", item, x, y, button, modifiers, delay);
    }
    function mouseMove(item, x, y, delay, buttons, modifiers) { qtest_mouse("move", item, x, y, buttons, modifiers, delay); }
    function mouseDrag(item, x, y, dx, dy, button, modifiers, delay) {
        qtest_mouse("press", item, x, y, button, modifiers, delay);
        qtest_mouse("move", item, x + dx / 2, y + dy / 2, button, modifiers, delay);
        qtest_mouse("move", item, x + dx, y + dy, button, modifiers, delay);
        qtest_mouse("release", item, x + dx, y + dy, button, modifiers, delay);
    }
    function mouseWheel(item, x, y, xDelta, yDelta, buttons, modifiers, delay) {
        QuickTestUtil.wheelEvent(item, qtest_number(x, -1), qtest_number(y, -1), qtest_number(xDelta, 0),
                                 qtest_number(yDelta, 0), qtest_number(buttons, Qt.NoButton),
                                 qtest_number(modifiers, Qt.NoModifier), qtest_number(delay, -1));
    }
    function qtest_key(action, key, modifiers, delay) {
        QuickTestUtil.keyEvent(action, testCase, key, qtest_number(modifiers, Qt.NoModifier), qtest_number(delay, -1));
    }
    function keyPress(key, modifiers, delay) { qtest_key("press", key, modifiers, delay); }
    function keyRelease(key, modifiers, delay) { qtest_key("release", key, modifiers, delay); }
    function keyClick(key, modifiers, delay) { qtest_key("click", key, modifiers, delay); }
    function keySequence(sequence) { QuickTestUtil.keySequence(testCase, sequence); }

    // Runs the functions of one test case; called by the runner when `when` is true.
    function qtest_runFunction(functionName, row) {
        qtest_function = functionName;
        qtest_tag = row === undefined || row === null ? "" : (row.tag === undefined ? "" : String(row.tag));
        qtest_expectedFailure = null;
        QuickTestUtil.startFunction(qtest_label());
        var ok = true;
        try {
            if (QuickTestUtil.hasFunction(testCase, "init") && functionName !== "initTestCase" &&
                    functionName !== "cleanupTestCase")
                testCase.init();
            if (!QuickTestUtil.hasFunction(testCase, functionName))
                ;
            else if (row === undefined || row === null)
                testCase[functionName]();
            else
                testCase[functionName](row);
        } catch (e) {
            ok = false;
            var text = String(e && e.message !== undefined ? e.message : e);
            if (text.indexOf("QtQuickTest::") !== 0)
                QuickTestUtil.fail(qtest_label(), text);
        }
        try {
            if (QuickTestUtil.hasFunction(testCase, "cleanup") && functionName !== "initTestCase" &&
                    functionName !== "cleanupTestCase")
                testCase.cleanup();
        } catch (e2) {
            var text2 = String(e2 && e2.message !== undefined ? e2.message : e2);
            if (text2.indexOf("QtQuickTest::") !== 0)
                QuickTestUtil.fail(qtest_label(), text2);
        }
        qtest_destroyTemporaryObjects();
        QuickTestUtil.finishFunction(qtest_label());
        return ok;
    }

    function qtest_run(only) {
        running = true;
        QuickTestUtil.startTestCase(name.length > 0 ? name : "TestCase");
        qtest_runFunction("initTestCase");
        var functions = QuickTestUtil.testFunctions(testCase);
        for (var i = 0; i < functions.length; ++i) {
            var fn = functions[i];
            if (only && only.length > 0 && only.indexOf(fn) < 0)
                continue;
            if (QuickTestUtil.hasFunction(testCase, fn + "_data")) {
                var rows = testCase[fn + "_data"]();
                if (!rows || rows.length === 0) {
                    qtest_runFunction(fn);
                    continue;
                }
                for (var r = 0; r < rows.length; ++r)
                    qtest_runFunction(fn, rows[r]);
            } else {
                qtest_runFunction(fn);
            }
        }
        qtest_runFunction("cleanupTestCase");
        running = false;
        completed = true;
        QuickTestUtil.finishTestCase(name.length > 0 ? name : "TestCase");
    }
}
