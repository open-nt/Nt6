// MIT License - see LICENSE
#pragma once

#include <QtCore/qlist.h>
#include <QtCore/qobject.h>
#include <QtCore/qstringlist.h>
#include <QtCore/qvariant.h>

class QQuickItem;
class QQuickWindow;

// QuickTestUtil: the C++ side of TestCase and SignalSpy, a singleton of the QtTest module. It lists the test
// functions of a test case, reports results to the run's logger, waits and sends mouse and key events.
class QuickTestUtil : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool windowShown READ windowShown NOTIFY windowShownChanged)

public:
    explicit QuickTestUtil(QObject *parent = nullptr);
    ~QuickTestUtil() override;

    bool windowShown() const;
    // The utilities of the engines alive, told when the window is shown.
    static QList<QuickTestUtil *> &instances();
    Q_INVOKABLE bool isPolishScheduled(QQuickItem *item) const;
    Q_INVOKABLE bool waitForItemPolished(QQuickItem *item, int timeout);

    Q_INVOKABLE QStringList testFunctions(QObject *testCase) const;
    Q_INVOKABLE bool hasFunction(QObject *testCase, const QString &name) const;

    Q_INVOKABLE void startTestCase(const QString &name);
    Q_INVOKABLE void finishTestCase(const QString &name);
    Q_INVOKABLE void startFunction(const QString &label);
    Q_INVOKABLE void finishFunction(const QString &label);
    Q_INVOKABLE void fail(const QString &label, const QString &message);
    Q_INVOKABLE void expectedFailure(const QString &label, const QString &message);
    Q_INVOKABLE void skip(const QString &label, const QString &message);
    Q_INVOKABLE void warn(const QString &label, const QString &message);
    Q_INVOKABLE void ignoreWarning(const QString &message);
    Q_INVOKABLE void failOnWarning(const QString &message);

    Q_INVOKABLE void wait(int ms);
    Q_INVOKABLE void sleep(int ms);
    Q_INVOKABLE bool isQObject(const QVariant &value) const;
    Q_INVOKABLE bool sameValue(const QVariant &a, const QVariant &b) const;
    Q_INVOKABLE QObject *findChild(QObject *parent, const QString &objectName) const;
    Q_INVOKABLE QVariant grabImage(QQuickItem *item) const;

    Q_INVOKABLE void mouseEvent(const QString &action, QQuickItem *item, qreal x, qreal y, int button, int modifiers,
                                int delay);
    Q_INVOKABLE void wheelEvent(QQuickItem *item, qreal x, qreal y, int xDelta, int yDelta, int buttons, int modifiers,
                                int delay);
    Q_INVOKABLE void keyEvent(const QString &action, QQuickItem *item, const QVariant &key, int modifiers, int delay);
    Q_INVOKABLE void keySequence(QQuickItem *item, const QVariant &sequence);

signals:
    void windowShownChanged() { emitSignal(&QuickTestUtil::windowShownChanged); }
};
