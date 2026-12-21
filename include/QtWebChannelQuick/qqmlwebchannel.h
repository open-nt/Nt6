// MIT License - see LICENSE
#pragma once

#include <QtCore/qlist.h>
#include <QtCore/qvariant.h>
#include <QtQml/qqmllist.h>
#include <QtWebChannel/qwebchannel.h>

class QQmlWebChannelAttached;

class QQmlWebChannel : public QWebChannel {
    Q_OBJECT
    Q_PROPERTY(QQmlListProperty<QObject> transports READ transports)
    Q_PROPERTY(QQmlListProperty<QObject> registeredObjects READ registeredObjects)
public:
    explicit QQmlWebChannel(QObject *parent = nullptr);
    ~QQmlWebChannel() override;

    Q_INVOKABLE void registerObjects(const QVariantMap &objects);
    QQmlListProperty<QObject> registeredObjects();
    QQmlListProperty<QObject> transports();

    static QQmlWebChannelAttached *qmlAttachedProperties(QObject *object);

public slots:
    void connectTo(QObject *transport);
    void disconnectFrom(QObject *transport);

private:
    void track(QObject *object);
    void objectIdChanged(QObject *object, const QString &id);
    static void registeredAppend(QQmlListProperty<QObject> *list, QObject *object);
    static qsizetype registeredCount(QQmlListProperty<QObject> *list);
    static QObject *registeredAt(QQmlListProperty<QObject> *list, qsizetype index);
    static void registeredClear(QQmlListProperty<QObject> *list);
    static void transportAppend(QQmlListProperty<QObject> *list, QObject *transport);
    static qsizetype transportCount(QQmlListProperty<QObject> *list);
    static QObject *transportAt(QQmlListProperty<QObject> *list, qsizetype index);
    static void transportClear(QQmlListProperty<QObject> *list);

    QList<QObject *> m_registered;
    QList<QObject *> m_transports;
};
