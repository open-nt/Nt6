// MIT License - see LICENSE
#pragma once

#include <QtCore/qhash.h>
#include <QtCore/qobject.h>
#include <QtCore/qstring.h>

#include <memory>

class QWebChannelAbstractTransport;

class QWebChannel : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool blockUpdates READ blockUpdates WRITE setBlockUpdates NOTIFY blockUpdatesChanged)
    Q_PROPERTY(int propertyUpdateInterval READ propertyUpdateInterval WRITE setPropertyUpdateInterval)
public:
    explicit QWebChannel(QObject *parent = nullptr);
    ~QWebChannel() override;

    void registerObjects(const QHash<QString, QObject *> &objects);
    QHash<QString, QObject *> registeredObjects() const;
    Q_INVOKABLE void registerObject(const QString &id, QObject *object);
    Q_INVOKABLE void deregisterObject(QObject *object);

    bool blockUpdates() const;
    void setBlockUpdates(bool block);
    int propertyUpdateInterval() const;
    void setPropertyUpdateInterval(int ms);

public slots:
    void connectTo(QWebChannelAbstractTransport *transport);
    void disconnectFrom(QWebChannelAbstractTransport *transport);

signals:
    /*!
        This signal is emitted when blockUpdates() changes to \a block.
    */
    void blockUpdatesChanged(bool block) { emitSignal(&QWebChannel::blockUpdatesChanged, block); }

private:
    struct Private;
    std::unique_ptr<Private> d;
};
