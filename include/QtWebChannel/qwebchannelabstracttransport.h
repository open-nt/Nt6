// MIT License - see LICENSE
#pragma once

#include <QtCore/qjsonobject.h>
#include <QtCore/qobject.h>

class QWebChannelAbstractTransport : public QObject {
    Q_OBJECT
public:
    explicit QWebChannelAbstractTransport(QObject *parent = nullptr);
    ~QWebChannelAbstractTransport() override;

public slots:
    virtual void sendMessage(const QJsonObject &message) = 0;

signals:
    /*!
        This signal is emitted when a \a message comes from the client on the other side of \a transport, this
        transport.
    */
    void messageReceived(const QJsonObject &message, QWebChannelAbstractTransport *transport) {
        emitSignal(&QWebChannelAbstractTransport::messageReceived, message, transport);
    }
};
