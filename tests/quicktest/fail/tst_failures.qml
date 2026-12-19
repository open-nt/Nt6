import QtQuick
import QtTest

TestCase {
    name: "Failures"

    function test_compareFails() { compare(1, 2, "numbers") }
    function test_verifyFails() { verify(false, "never true") }
    function test_throws() { throw new Error("thrown by the test") }
    function test_unexpectedPass() {
        expectFail("", "should fail")
        compare(1, 1)
    }
    function test_passes() { compare(3, 3) }
}
