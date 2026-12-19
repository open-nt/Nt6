// MIT License - see LICENSE
//
// Overview page about Nt Quick Test for the NDoc documentation. This file holds only a documentation
// comment and is not part of the library.

/*!
    \page nt-quicktest.html
    \title Using Nt Quick Test
    \ingroup guides
    \brief How to write tests in QML with TestCase and SignalSpy, and run them with QUICK_TEST_MAIN.

    Nt Quick Test runs tests written in QML, as Qt Quick Test does. A test is a \c tst_*.qml file whose
    \c TestCase objects hold functions named \c test_something; a small C++ program finds the files, loads
    each into a window and runs the functions, and reports them as Nt Test does:

    \code
    // tst_maths.cpp
    #include <QtQuickTest>
    QUICK_TEST_MAIN(maths)
    \endcode

    \code
    find_package(Nt6 REQUIRED)
    add_executable(tst_maths tst_maths.cpp)
    target_link_libraries(tst_maths PRIVATE Nt::QuickTest)
    target_compile_definitions(tst_maths PRIVATE QUICK_TEST_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
    add_test(NAME tst_maths COMMAND tst_maths)
    \endcode

    \c Nt::QuickTest is also \c Qt6::QuickTest, so the \c CMakeLists.txt of a Qt project builds unchanged.

    \section1 Writing a Test

    \code
    import QtQuick
    import QtTest

    Item {
        width: 200; height: 100

        Rectangle {
            id: button
            width: 100; height: 40
            property int clicks: 0
            signal tapped()
            MouseArea { anchors.fill: parent; onClicked: { button.clicks += 1; button.tapped() } }
        }

        SignalSpy { id: spy; target: button; signalName: "tapped" }

        TestCase {
            name: "Button"
            when: windowShown

            function test_click() {
                mouseClick(button)
                compare(button.clicks, 1)
                compare(spy.count, 1)
            }

            function test_square_data() {
                return [ { tag: "two", value: 2, square: 4 }, { tag: "three", value: 3, square: 9 } ]
            }

            function test_square(data) { compare(data.value * data.value, data.square) }
        }
    }
    \endcode

    The functions of a test case run in the order of their names, between \c initTestCase() and
    \c cleanupTestCase(), each between \c init() and \c cleanup() when the test case has them. A function
    \c test_x_data() that returns an array of rows makes \c test_x() run once for each row, with the row
    as its argument and its \c tag in the report. A test case waits for its \c when to be true;
    \c windowShown is true once the window of the file is shown.

    \table
    \header \li Functions \li What they do
    \row \li \c compare(), \c fuzzyCompare(), \c verify(), \c fail()
         \li end the function with a failure, showing the actual and expected values; \c compare() compares
             arrays and objects member by member
    \row \li \c tryCompare(), \c tryVerify(), \c wait(), \c sleep(), \c waitForRendering(),
             \c waitForItemPolished(), \c isPolishScheduled()
         \li wait, running the event loop, for a property to take a value or a function to return true
    \row \li \c skip(), \c expectFail(), \c expectFailContinue(), \c warn(), \c ignoreWarning(),
             \c failOnWarning()
         \li skips, expected failures, and warnings that are expected or that fail the test
    \row \li \c mouseClick(), \c mousePress(), \c mouseRelease(), \c mouseMove(), \c mouseDrag(),
             \c mouseDoubleClickSequence(), \c mouseWheel(), \c keyClick(), \c keyPress(), \c keyRelease(),
             \c keySequence()
         \li events sent to the window, at a point of an item (its centre by default); keys are \c Qt.Key
             values or one-letter strings
    \row \li \c createTemporaryObject(), \c createTemporaryQmlObject(), \c findChild(), \c grabImage()
         \li objects destroyed after the function, and children found by \c objectName
    \endtable

    \c SignalSpy counts the emissions of the signal \c signalName of \c target, with their arguments in
    \c signalArguments; \c clear() starts again and \c wait() waits for the next one.

    \section1 Running the Tests

    The program runs every \c tst_*.qml file under \c QUICK_TEST_SOURCE_DIR, or under the directory or file
    given with \c{-input}. Function names on the command line, \c test_x or \c Case::test_x, run only those.
    \c{-o file,format} writes the report to a file in the \c txt, \c junitxml or \c tap format, \c -import
    adds an import path, and \c -silent and \c -v2 change how much is reported. The program returns the
    number of failures:

    \code
    ********* Start testing of maths *********
    PASS   : maths::Button::initTestCase()
    PASS   : maths::Button::test_click()
    PASS   : maths::Button::test_square(two)
    PASS   : maths::Button::test_square(three)
    PASS   : maths::Button::cleanupTestCase()
    Totals: 5 passed, 0 failed, 0 skipped, 0 blacklisted, 31ms
    ********* Finished testing of maths *********
    \endcode

    \c QUICK_TEST_MAIN_WITH_SETUP(name, Setup) makes an object of the class \c Setup first and calls its
    slots \c applicationAvailable(), \c qmlEngineAvailable(QQmlEngine *) for the engine of each file, and
    \c cleanupTestCase() at the end, each one only if the class has it.

    \section1 Not Yet Supported

    Benchmarks (\c benchmark_ functions), touch events, \c TestCase.visible windows of their own, the
    pixel functions of the image that \c grabImage() returns, and the \c qmltestrunner program. A failure
    has no file and line of its own.
*/
