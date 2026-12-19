// MIT License - see LICENSE
#pragma once

#include <QtQml/qqmllist.h>
#include <QtQml/qqmlparserstatus.h>
#include <QtQuick/qquickwindow.h>

// The "close" of Window's closing signal: clearing accepted keeps the window open.
class QQuickCloseEvent : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool accepted READ isAccepted WRITE setAccepted)
public:
    QQuickCloseEvent() = default;
    bool isAccepted() const { return m_accepted; }
    void setAccepted(bool accepted) { m_accepted = accepted; }

private:
    bool m_accepted = true;
};

// Window, as QML makes it: a QQuickWindow whose declared items go into its content item, and which shows
// itself once it is complete if it is visible.
class QQuickWindowQmlImpl : public QQuickWindow, public QQmlParserStatus {
    Q_OBJECT
    Q_PROPERTY(bool visible READ isVisible WRITE setWindowVisible NOTIFY visibleChanged)
    Q_PROPERTY(QQmlListProperty<QObject> data READ data)
    Q_PROPERTY(bool active READ isActive NOTIFY activeChanged)
    Q_CLASSINFO("DefaultProperty", "data")

public:
    explicit QQuickWindowQmlImpl(QWindow *parent = nullptr);
    ~QQuickWindowQmlImpl() override;

    void setWindowVisible(bool visible);
    QQmlListProperty<QObject> data();

    void classBegin() override;
    void componentComplete() override;

signals:
    void closing(QQuickCloseEvent *close) { emitSignal(&QQuickWindowQmlImpl::closing, close); }

protected:
    void closeEvent(QCloseEvent *event) override;

private:
    static void dataAppend(QQmlListProperty<QObject> *prop, QObject *object);
    static qsizetype dataCount(QQmlListProperty<QObject> *prop);
    static QObject *dataAt(QQmlListProperty<QObject> *prop, qsizetype index);
    static void dataClear(QQmlListProperty<QObject> *prop);

    QList<QObject *> m_data;
    bool m_complete = true;
    bool m_pendingVisible = false;
};
