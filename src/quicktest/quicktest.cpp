// MIT License - see LICENSE
//
// Nt Quick Test: runs the TestCase objects of QML documents (tst_*.qml) and reports them as Nt Test does.
#include <QtQuickTest/quicktest.h>

#include "quicktest_p.h"

#include "qtestlog_p.h"
#include "qqmlengine_p.h"
#include "qquickitem_p.h"

#include <QtCore/qcoreapplication.h>
#include <QtCore/qdir.h>
#include <QtCore/qdiriterator.h>
#include <QtCore/qelapsedtimer.h>
#include <QtCore/qfileinfo.h>
#include <QtCore/qthread.h>
#include <QtGui/qguiapplication.h>
#include <QtGui/qimage.h>
#include <QtQml/qjsvalue.h>
#include <QtQml/qqml.h>
#include <QtQml/qqmlengine.h>
#include <QtQuick/qquickitem.h>
#include <QtQuick/qquickview.h>
#include <QtQuick/qquickwindow.h>
#include <QtTest/qtest.h>
#include <QtTest/qtestkeyboard.h>
#include <QtTest/qtestmouse.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <memory>

static void initResources() { Q_INIT_RESOURCE(ntquicktest); }

namespace {

// The state of a run: the logger, the totals and the function being run.
struct Run {
    std::unique_ptr<QTestPrivate::Logger> logger;
    QTestPrivate::Totals totals;
    QString program;
    QStringList filters;
    QPointer<QQuickWindow> window;
    QString label;
    bool failed = false;
    bool skipped = false;
    QElapsedTimer timer;
    QStringList ignored;
    QStringList failOn;
    QtMessageHandler previousHandler = nullptr;
};

Run *g_run = nullptr;

std::string utf8(const QString &s) { return s.toStdString(); }

QString fullLabel(const QString &label) { return g_run ? g_run->program + QStringLiteral("::") + label : label; }

void messageHandler(QtMsgType type, const QMessageLogContext &context, const QString &message) {
    if (!g_run) {
        return;
    }
    if (type == QtWarningMsg || type == QtCriticalMsg) {
        for (qsizetype i = 0; i < g_run->ignored.size(); ++i) {
            if (message == g_run->ignored.at(i)) {
                g_run->ignored.removeAt(i);
                return;
            }
        }
        if (g_run->failOn.contains(message) && !g_run->label.isEmpty()) {
            g_run->failed = true;
            g_run->logger->event(QTestPrivate::Event::Fail, utf8(fullLabel(g_run->label)),
                                 utf8(QStringLiteral("Received a warning that resulted in a failure: ") + message),
                                 nullptr, 0);
            return;
        }
    }
    QTestPrivate::Event event = QTestPrivate::Event::Debug;
    switch (type) {
    case QtDebugMsg:
        event = QTestPrivate::Event::Debug;
        break;
    case QtInfoMsg:
        event = QTestPrivate::Event::Info;
        break;
    case QtWarningMsg:
        event = QTestPrivate::Event::Warning;
        break;
    case QtCriticalMsg:
        event = QTestPrivate::Event::Critical;
        break;
    case QtFatalMsg:
        event = QTestPrivate::Event::Fatal;
        break;
    }
    g_run->logger->event(event, utf8(fullLabel(g_run->label.isEmpty() ? QStringLiteral("unknown") : g_run->label)),
                         utf8(message), context.file, context.line);
}

// The point of `item` at x, y (its centre when they are not given), in its window.
QPoint windowPoint(QQuickItem *item, qreal x, qreal y) {
    if (!item)
        return QPoint();
    if (!std::isfinite(x) || x < 0)
        x = item->width() / 2;
    if (!std::isfinite(y) || y < 0)
        y = item->height() / 2;
    return item->mapToScene(QPointF(x, y)).toPoint();
}

QWindow *windowOf(QQuickItem *item) {
    if (item && item->window())
        return item->window();
    return g_run ? g_run->window.data() : nullptr;
}

Qt::KeyboardModifiers toModifiers(int modifiers) {
    return Qt::KeyboardModifiers(static_cast<Qt::KeyboardModifier>(modifiers));
}

Qt::MouseButton mouseButton(int button) { return button == 0 ? Qt::LeftButton : static_cast<Qt::MouseButton>(button); }

void registerTypes() {
    static bool registered = false;
    if (registered)
        return;
    registered = true;
    initResources();
    qmlRegisterSingletonType<QuickTestUtil>("QtTest", 1, 0, "QuickTestUtil", [](QQmlEngine *, QJSEngine *) {
        return static_cast<QObject *>(new QuickTestUtil);
    });
    qmlRegisterType(QUrl(QStringLiteral("qrc:/nt/quicktest/TestCase.qml")), "QtTest", 1, 0, "TestCase");
    qmlRegisterType(QUrl(QStringLiteral("qrc:/nt/quicktest/SignalSpy.qml")), "QtTest", 1, 0, "SignalSpy");
}

// The TestCase objects of a document, in the order they were made.
QList<QObject *> testCases(QObject *root) {
    QList<QObject *> cases;
    if (!root)
        return cases;
    if (root->property("qtest_isTestCase").toBool())
        cases.append(root);
    for (QObject *child : root->findChildren<QObject *>())
        if (child->property("qtest_isTestCase").toBool())
            cases.append(child);
    return cases;
}

bool waitFor(const std::function<bool()> &condition, int timeout) {
    QElapsedTimer timer;
    timer.start();
    while (!condition()) {
        if (timer.elapsed() >= timeout)
            return false;
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
        QThread::msleep(5);
    }
    return true;
}

} // namespace

QuickTestUtil::QuickTestUtil(QObject *parent) : QObject(parent) { instances().append(this); }

QuickTestUtil::~QuickTestUtil() { instances().removeAll(this); }

QList<QuickTestUtil *> &QuickTestUtil::instances() {
    static QList<QuickTestUtil *> list;
    return list;
}

bool QuickTestUtil::isPolishScheduled(QQuickItem *item) const { return QQuickTest::qIsPolishScheduled(item); }

bool QuickTestUtil::waitForItemPolished(QQuickItem *item, int timeout) {
    return QQuickTest::qWaitForPolish(item, timeout < 0 ? 5000 : timeout);
}

bool QuickTestUtil::windowShown() const { return g_run && g_run->window && g_run->window->isExposed(); }

QStringList QuickTestUtil::testFunctions(QObject *testCase) const {
    QStringList names;
    QtQmlPrivate::EngineData *data = QtQmlPrivate::EngineData::of(testCase);
    QtQmlPrivate::ObjectData *object = data ? data->data(testCase, false) : nullptr;
    if (!object)
        return names;
    const QString caseName = testCase->property("name").toString();
    for (auto it = object->methods.cbegin(); it != object->methods.cend(); ++it) {
        const QString &name = it.key();
        if (!name.startsWith(QLatin1String("test_")) || name.endsWith(QLatin1String("_data")))
            continue;
        if (g_run && !g_run->filters.isEmpty()) {
            bool wanted = false;
            for (const QString &filter : std::as_const(g_run->filters))
                wanted =
                    wanted || filter == name || filter == caseName + QStringLiteral("::") + name || filter == caseName;
            if (!wanted)
                continue;
        }
        names.append(name);
    }
    std::sort(names.begin(), names.end());
    return names;
}

bool QuickTestUtil::hasFunction(QObject *testCase, const QString &name) const {
    QtQmlPrivate::EngineData *data = QtQmlPrivate::EngineData::of(testCase);
    QtQmlPrivate::ObjectData *object = data ? data->data(testCase, false) : nullptr;
    return object && object->methods.contains(name);
}

void QuickTestUtil::startTestCase(const QString &) {}

void QuickTestUtil::finishTestCase(const QString &) {}

void QuickTestUtil::startFunction(const QString &label) {
    if (!g_run)
        return;
    g_run->label = label;
    g_run->failed = false;
    g_run->skipped = false;
    g_run->ignored.clear();
    g_run->timer.start();
}

void QuickTestUtil::finishFunction(const QString &label) {
    if (!g_run)
        return;
    for (const QString &message : std::as_const(g_run->ignored)) {
        g_run->logger->event(QTestPrivate::Event::Info, utf8(fullLabel(label)),
                             utf8(QStringLiteral("Did not receive message: \"") + message + QLatin1Char('"')), nullptr,
                             0);
    }
    QTestPrivate::Outcome outcome = QTestPrivate::Outcome::Pass;
    if (g_run->failed) {
        outcome = QTestPrivate::Outcome::Fail;
        ++g_run->totals.failed;
    } else if (g_run->skipped) {
        outcome = QTestPrivate::Outcome::Skip;
        ++g_run->totals.skipped;
    } else {
        ++g_run->totals.passed;
    }
    g_run->logger->rowFinished(outcome, utf8(fullLabel(label)), g_run->timer.elapsed());
    g_run->label.clear();
}

void QuickTestUtil::fail(const QString &label, const QString &message) {
    if (!g_run)
        return;
    g_run->failed = true;
    g_run->logger->event(QTestPrivate::Event::Fail, utf8(fullLabel(label)), utf8(message), nullptr, 0);
}

void QuickTestUtil::expectedFailure(const QString &label, const QString &message) {
    if (g_run)
        g_run->logger->event(QTestPrivate::Event::XFail, utf8(fullLabel(label)), utf8(message), nullptr, 0);
}

void QuickTestUtil::skip(const QString &label, const QString &message) {
    if (!g_run)
        return;
    g_run->skipped = true;
    g_run->logger->event(QTestPrivate::Event::Skip, utf8(fullLabel(label)), utf8(message), nullptr, 0);
}

void QuickTestUtil::warn(const QString &label, const QString &message) {
    if (g_run)
        g_run->logger->event(QTestPrivate::Event::Warning, utf8(fullLabel(label)), utf8(message), nullptr, 0);
}

void QuickTestUtil::ignoreWarning(const QString &message) {
    if (g_run)
        g_run->ignored.append(message);
}

void QuickTestUtil::failOnWarning(const QString &message) {
    if (g_run)
        g_run->failOn.append(message);
}

void QuickTestUtil::wait(int ms) { QTest::qWait(std::max(0, ms)); }

void QuickTestUtil::sleep(int ms) { QTest::qSleep(std::max(0, ms)); }

bool QuickTestUtil::isQObject(const QVariant &value) const {
    return (value.metaType().flags() & QMetaType::PointerToQObject) != 0;
}

bool QuickTestUtil::sameValue(const QVariant &a, const QVariant &b) const { return a == b; }

QObject *QuickTestUtil::findChild(QObject *parent, const QString &objectName) const {
    if (!parent)
        return nullptr;
    if (auto *item = qobject_cast<QQuickItem *>(parent)) {
        // Visual children first, as they need not be QObject children.
        QList<QQuickItem *> pending = item->childItems();
        while (!pending.isEmpty()) {
            QQuickItem *child = pending.takeFirst();
            if (child->objectName() == objectName)
                return child;
            pending += child->childItems();
        }
    }
    return parent->findChild<QObject *>(objectName);
}

QVariant QuickTestUtil::grabImage(QQuickItem *item) const {
    if (!item || !item->window())
        return QVariant();
    const QImage image = item->window()->grabWindow();
    const QRectF rect = item->mapRectToScene(QRectF(0, 0, item->width(), item->height()));
    return QVariant::fromValue(image.copy(rect.toRect()));
}

void QuickTestUtil::mouseEvent(const QString &action, QQuickItem *item, qreal x, qreal y, int button, int modifiers,
                               int delay) {
    QWindow *window = windowOf(item);
    if (!window)
        return;
    const QPoint pos = windowPoint(item, x, y);
    const auto mods = toModifiers(modifiers);
    if (action == QLatin1String("press"))
        QTest::mousePress(window, mouseButton(button), mods, pos, delay);
    else if (action == QLatin1String("release"))
        QTest::mouseRelease(window, mouseButton(button), mods, pos, delay);
    else if (action == QLatin1String("click"))
        QTest::mouseClick(window, mouseButton(button), mods, pos, delay);
    else if (action == QLatin1String("doubleclick"))
        QTest::mouseDClick(window, mouseButton(button), mods, pos, delay);
    else if (action == QLatin1String("move"))
        QTest::mouseMove(window, pos, delay);
}

void QuickTestUtil::wheelEvent(QQuickItem *item, qreal x, qreal y, int xDelta, int yDelta, int buttons, int modifiers,
                               int delay) {
    QWindow *window = windowOf(item);
    if (!window)
        return;
    if (delay > 0)
        QTest::qWait(delay);
    const QPoint pos = windowPoint(item, x, y);
    QWheelEvent event(pos, window->mapToGlobal(pos), QPoint(), QPoint(xDelta, yDelta),
                      Qt::MouseButtons(static_cast<Qt::MouseButton>(buttons)), toModifiers(modifiers),
                      Qt::NoScrollPhase, false);
    QCoreApplication::sendEvent(window, &event);
}

void QuickTestUtil::keyEvent(const QString &action, QQuickItem *item, const QVariant &key, int modifiers, int delay) {
    QWindow *window = windowOf(item);
    if (!window)
        return;
    const auto mods = toModifiers(modifiers);
    if (key.metaType().id() == QMetaType::QString) {
        const QString text = key.toString();
        if (text.isEmpty())
            return;
        const char ascii = text.at(0).toLatin1();
        if (action == QLatin1String("press"))
            QTest::keyPress(window, ascii, mods, delay);
        else if (action == QLatin1String("release"))
            QTest::keyRelease(window, ascii, mods, delay);
        else
            QTest::keyClick(window, ascii, mods, delay);
        return;
    }
    const auto k = static_cast<Qt::Key>(key.toInt());
    if (action == QLatin1String("press"))
        QTest::keyPress(window, k, mods, delay);
    else if (action == QLatin1String("release"))
        QTest::keyRelease(window, k, mods, delay);
    else
        QTest::keyClick(window, k, mods, delay);
}

void QuickTestUtil::keySequence(QQuickItem *item, const QVariant &sequence) {
    QWindow *window = windowOf(item);
    if (!window)
        return;
    QTest::keyClicks(window, sequence.toString());
}

/*!
    \namespace QQuickTest
    \inheaderfile QtQuickTest/quicktest.h
    \brief The QQuickTest namespace has functions for C++ tests of Qt Quick items.

    \differences
    Only qIsPolishScheduled() and qWaitForPolish() for items, not for windows.
    \enddifferences
*/

/*!
    Returns \c true if \a item has asked to be polished and has not been yet; otherwise returns \c false.

    \sa qWaitForPolish(), QQuickItem::polish()
*/
bool QQuickTest::qIsPolishScheduled(const QQuickItem *item) {
    return item && QQuickItemPrivate::get(item)->polishScheduled;
}

/*!
    Waits up to \a timeout milliseconds, running the event loop, for \a item to be polished. Returns \c true if
    it was; otherwise returns \c false.

    \sa qIsPolishScheduled()
*/
bool QQuickTest::qWaitForPolish(const QQuickItem *item, int timeout) {
    return waitFor([item] { return !qIsPolishScheduled(item); }, timeout);
}

// Runs the tests of the QML files under sourceDir (or the -input path), with `setup` told of the application and of
// each engine; returns the number of failures.
int quick_test_main_with_setup(int argc, char **argv, const char *name, const char *sourceDir, QObject *setup) {
    std::unique_ptr<QGuiApplication> app;
    if (!QCoreApplication::instance())
        app = std::make_unique<QGuiApplication>(argc, argv);
    Run run;
    run.program = QString::fromUtf8(name ? name : "qmltest");
    QString input = qEnvironmentVariable("QUICK_TEST_SOURCE_DIR");
    if (input.isEmpty() && sourceDir)
        input = QString::fromLocal8Bit(sourceDir);
    QStringList importPaths;
    std::string format = "txt";
    std::FILE *output = stdout;
    QTestPrivate::Verbosity verbosity = QTestPrivate::Verbosity::Normal;
    for (int i = 1; i < argc; ++i) {
        const char *arg = argv[i];
        if (std::strcmp(arg, "-input") == 0 && i + 1 < argc) {
            input = QString::fromLocal8Bit(argv[++i]);
        } else if (std::strcmp(arg, "-import") == 0 && i + 1 < argc) {
            importPaths.append(QString::fromLocal8Bit(argv[++i]));
        } else if (std::strcmp(arg, "-o") == 0 && i + 1 < argc) {
            const QString spec = QString::fromLocal8Bit(argv[++i]);
            const qsizetype comma = spec.lastIndexOf(QLatin1Char(','));
            const QString file = comma < 0 ? spec : spec.left(comma);
            if (comma >= 0)
                format = spec.mid(comma + 1).toStdString();
            if (file != QLatin1String("-")) {
                std::FILE *f = std::fopen(file.toLocal8Bit().constData(), "w");
                if (f)
                    output = f;
            }
        } else if (std::strcmp(arg, "-txt") == 0 || std::strcmp(arg, "-junitxml") == 0 ||
                   std::strcmp(arg, "-tap") == 0) {
            format = arg + 1;
        } else if (std::strcmp(arg, "-silent") == 0) {
            verbosity = QTestPrivate::Verbosity::Silent;
        } else if (std::strcmp(arg, "-v1") == 0 || std::strcmp(arg, "-v2") == 0) {
            verbosity = QTestPrivate::Verbosity::Verbose;
        } else if (arg[0] != '-') {
            run.filters.append(QString::fromLocal8Bit(arg));
        }
    }
    if (input.isEmpty())
        input = QDir::currentPath();
    run.logger = QTestPrivate::createLogger(format, output, verbosity);
    if (!run.logger) {
        std::fprintf(stderr, "Unknown output format %s\n", format.c_str());
        return 1;
    }
    g_run = &run;
    registerTypes();
    if (setup)
        QMetaObject::invokeMethod(setup, "applicationAvailable");

    QStringList files;
    const QFileInfo inputInfo(input);
    if (inputInfo.isFile()) {
        files.append(inputInfo.absoluteFilePath());
    } else {
        QDirIterator it(input, {QStringLiteral("tst_*.qml")}, QDir::Files, QDirIterator::Subdirectories);
        while (it.hasNext())
            files.append(it.next());
        std::sort(files.begin(), files.end());
    }

    QElapsedTimer elapsed;
    elapsed.start();
    run.logger->begin(utf8(run.program));
    run.previousHandler = qInstallMessageHandler(messageHandler);
    if (files.isEmpty()) {
        run.logger->event(QTestPrivate::Event::Fail, utf8(run.program + QStringLiteral("::initTestCase()")),
                          utf8(QStringLiteral("No test files found in ") + input), nullptr, 0);
        ++run.totals.failed;
    }
    for (const QString &file : std::as_const(files)) {
        QQmlEngine engine;
        for (const QString &path : std::as_const(importPaths))
            engine.addImportPath(path);
        if (setup)
            QMetaObject::invokeMethod(setup, "qmlEngineAvailable", Q_ARG(QQmlEngine *, &engine));
        QQuickView view(&engine, nullptr);
        view.setSource(QUrl::fromLocalFile(file));
        QObject *root = view.rootObject();
        if (!root) {
            QString errors;
            for (const QQmlError &error : view.errors())
                errors += error.toString() + QLatin1Char('\n');
            run.logger->event(
                QTestPrivate::Event::Fail,
                utf8(run.program + QStringLiteral("::") + QFileInfo(file).baseName() + QStringLiteral("::compile()")),
                utf8(errors.trimmed()), nullptr, 0);
            ++run.totals.failed;
            continue;
        }
        if (view.width() <= 0 || view.height() <= 0)
            view.resize(200, 200);
        run.window = &view;
        view.show();
        waitFor([&view] { return view.isExposed(); }, 5000);
        for (QuickTestUtil *util : std::as_const(QuickTestUtil::instances()))
            emit util->windowShownChanged();
        QCoreApplication::processEvents();
        for (QObject *testCase : testCases(root)) {
            const QString caseName = testCase->property("name").toString();
            if (!waitFor([testCase] { return testCase->property("when").toBool(); }, 5000)) {
                run.logger->event(
                    QTestPrivate::Event::Fail,
                    utf8(run.program + QStringLiteral("::") + caseName + QStringLiteral("::initTestCase()")),
                    "the condition of 'when' was never met", nullptr, 0);
                ++run.totals.failed;
                continue;
            }
            const QJSValue object = engine.newQObject(testCase);
            QJSEngine::setObjectOwnership(testCase, QJSEngine::CppOwnership);
            const QJSValue result = object.property(QStringLiteral("qtest_run")).callWithInstance(object);
            if (result.isError())
                run.logger->event(QTestPrivate::Event::Fail, utf8(run.program + QStringLiteral("::") + caseName),
                                  utf8(result.toString()), nullptr, 0);
        }
        run.window = nullptr;
    }
    if (setup)
        QMetaObject::invokeMethod(setup, "cleanupTestCase");
    qInstallMessageHandler(run.previousHandler);
    run.totals.elapsedMs = elapsed.elapsed();
    run.logger->end(utf8(run.program), run.totals);
    g_run = nullptr;
    return std::min(run.totals.failed, 127);
}

// Runs the tests of the QML files under sourceDir, or under the -input path of the command line; returns the number
// of failures.
int quick_test_main(int argc, char **argv, const char *name, const char *sourceDir) {
    return quick_test_main_with_setup(argc, argv, name, sourceDir, nullptr);
}

#include "moc_quicktest_p.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
