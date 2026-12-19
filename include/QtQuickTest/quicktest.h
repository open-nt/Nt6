// MIT License - see LICENSE
#pragma once

#include <QtCore/qglobal.h>

class QObject;
class QQuickItem;

// Runs the QML tests of Nt Quick Test (the tst_*.qml files under sourceDir, or the -input path of the command line),
// with `setup` told of the application, of each engine and of the end of the run; returns the number of failures.
int quick_test_main_with_setup(int argc, char **argv, const char *name, const char *sourceDir, QObject *setup);
// Runs the QML tests under sourceDir; returns the number of failures.
int quick_test_main(int argc, char **argv, const char *name, const char *sourceDir);

namespace QQuickTest {
// Returns true if `item` waits to be polished.
bool qIsPolishScheduled(const QQuickItem *item);
// Waits up to `timeout` milliseconds for `item` to be polished; returns true if it was.
bool qWaitForPolish(const QQuickItem *item, int timeout = 5000);
} // namespace QQuickTest

// The directory of the tests: CMake sets it with target_compile_definitions(... QUICK_TEST_SOURCE_DIR="..."). The
// test program looks in the current directory without it.
#ifdef QUICK_TEST_SOURCE_DIR
#define NT_QUICK_TEST_SOURCE_DIR QUICK_TEST_SOURCE_DIR
#else
#define NT_QUICK_TEST_SOURCE_DIR nullptr
#endif

// The main() of a QML test program named `name`.
#define QUICK_TEST_MAIN(name)                                                                                          \
    int main(int argc, char **argv) { return quick_test_main(argc, argv, #name, NT_QUICK_TEST_SOURCE_DIR); }

// The main() of a QML test program whose QuickTestSetupClass has the slots applicationAvailable(),
// qmlEngineAvailable(QQmlEngine *) and cleanupTestCase(), each called if it is there.
#define QUICK_TEST_MAIN_WITH_SETUP(name, QuickTestSetupClass)                                                          \
    int main(int argc, char **argv) {                                                                                  \
        QuickTestSetupClass setup;                                                                                     \
        return quick_test_main_with_setup(argc, argv, #name, NT_QUICK_TEST_SOURCE_DIR, &setup);                        \
    }
