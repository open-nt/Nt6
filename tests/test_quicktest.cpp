// MIT License - see LICENSE
//
// Tests for Nt Quick Test: runs the QML tests of tests/quicktest/pass, which must all pass (an expected failure and a
// skip included), and those of tests/quicktest/fail, whose log must report each failure.
#include <QtCore/qfile.h>
#include <QtCore/qtemporarydir.h>
#include <QtGui/qguiapplication.h>
#include <QtQuickTest/quicktest.h>

#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

static int g_failures = 0;
#define CHECK(cond)                                                                                                    \
    do {                                                                                                               \
        if (!(cond)) {                                                                                                 \
            std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);                                                \
            ++g_failures;                                                                                              \
        }                                                                                                              \
    } while (0)

// Runs the tests of `dir` with the log in `log`; returns the result of quick_test_main().
static int runTests(const char *name, const QString &dir, const QString &log) {
    const std::string input = dir.toStdString();
    const std::string output = (log + QStringLiteral(",txt")).toStdString();
    std::vector<std::string> args = {name, "-input", input, "-o", output};
    std::vector<char *> argv;
    for (std::string &a : args)
        argv.push_back(a.data());
    argv.push_back(nullptr);
    return quick_test_main(static_cast<int>(args.size()), argv.data(), name, nullptr);
}

static QString readAll(const QString &path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()) : QString();
}

int main(int argc, char **argv) {
    ::setenv("QT_QPA_PLATFORM", "offscreen", 1);
    QGuiApplication app(argc, argv);
    QTemporaryDir dir;
    const QString source = QStringLiteral(NT_QUICK_TEST_DATA_DIR);

    const QString passLog = dir.filePath(QStringLiteral("pass.txt"));
    CHECK(runTests("tst_pass", source + QStringLiteral("/pass"), passLog) == 0);
    const QString pass = readAll(passLog);
    CHECK(pass.contains(QLatin1String("PASS   : tst_pass::Basics::initTestCase()")));
    CHECK(pass.contains(QLatin1String("PASS   : tst_pass::Basics::test_compare()")));
    CHECK(pass.contains(QLatin1String("PASS   : tst_pass::Basics::test_rows(one)")));
    CHECK(pass.contains(QLatin1String("PASS   : tst_pass::Basics::test_rows(three)")));
    CHECK(pass.contains(QLatin1String("PASS   : tst_pass::Basics::test_mouseAndSpy()")));
    CHECK(pass.contains(QLatin1String("PASS   : tst_pass::Basics::test_keys()")));
    CHECK(pass.contains(QLatin1String("PASS   : tst_pass::Basics::test_tryCompare()")));
    CHECK(pass.contains(QLatin1String("PASS   : tst_pass::Basics::test_temporaryObject()")));
    CHECK(pass.contains(QLatin1String("XFAIL  : tst_pass::Basics::test_expectFail() two is not three")));
    CHECK(pass.contains(QLatin1String("SKIP   : tst_pass::Basics::test_skip() not on this platform")));
    CHECK(pass.contains(QLatin1String("Totals: 10 passed, 0 failed, 1 skipped")));
    if (g_failures)
        std::printf("%s\n", pass.toUtf8().constData());

    const int before = g_failures;
    const QString failLog = dir.filePath(QStringLiteral("fail.txt"));
    CHECK(runTests("tst_fail", source + QStringLiteral("/fail"), failLog) == 4);
    const QString fail = readAll(failLog);
    CHECK(fail.contains(QLatin1String("FAIL!  : tst_fail::Failures::test_compareFails() numbers")));
    CHECK(fail.contains(QLatin1String("   Actual   (): 1")));
    CHECK(fail.contains(QLatin1String("   Expected (): 2")));
    CHECK(fail.contains(QLatin1String("FAIL!  : tst_fail::Failures::test_verifyFails() never true")));
    CHECK(fail.contains(QLatin1String("FAIL!  : tst_fail::Failures::test_throws()")));
    CHECK(fail.contains(QLatin1String("thrown by the test")));
    CHECK(fail.contains(QLatin1String("FAIL!  : tst_fail::Failures::test_unexpectedPass() XPASS: should fail")));
    CHECK(fail.contains(QLatin1String("PASS   : tst_fail::Failures::test_passes()")));
    CHECK(fail.contains(QLatin1String("Totals: 3 passed, 4 failed, 0 skipped")));
    if (g_failures != before)
        std::printf("%s\n", fail.toUtf8().constData());

    if (g_failures)
        std::printf("%d failure(s)\n", g_failures);
    else
        std::printf("all Nt Quick Test tests passed\n");
    return g_failures ? 1 : 0;
}
