// MIT License - see LICENSE
#pragma once

#include <QtCoap/qcoapmessage.h>
#include <QtCoap/qcoapnamespace.h>
#include <QtCoap/qcoaprequest.h>
#include <QtCore/qobject.h>
#include <QtCore/qstring.h>
#include <QtCore/qurl.h>
#include <QtCore/qvariant.h>
#include <QtNetwork/qabstractsocket.h>
#include <QtNetwork/qhostaddress.h>

#include <memory>

class QCoapReply;
class QCoapResourceDiscoveryReply;
class QCoapSecurityConfiguration;
struct QCoapClientPrivate;

class QCoapClient : public QObject {
    Q_OBJECT

public:
    explicit QCoapClient(QtCoap::SecurityMode securityMode = QtCoap::SecurityMode::NoSecurity,
                         QObject *parent = nullptr);
    ~QCoapClient() override;

    QCoapReply *get(const QCoapRequest &request);
    QCoapReply *get(const QUrl &url);
    QCoapReply *put(const QCoapRequest &request, const QByteArray &data = QByteArray());
    QCoapReply *put(const QCoapRequest &request, QIODevice *device);
    QCoapReply *put(const QUrl &url, const QByteArray &data = QByteArray());
    QCoapReply *post(const QCoapRequest &request, const QByteArray &data = QByteArray());
    QCoapReply *post(const QCoapRequest &request, QIODevice *device);
    QCoapReply *post(const QUrl &url, const QByteArray &data = QByteArray());
    QCoapReply *deleteResource(const QCoapRequest &request);
    QCoapReply *deleteResource(const QUrl &url);
    QCoapReply *observe(const QCoapRequest &request);
    QCoapReply *observe(const QUrl &url);
    void cancelObserve(QCoapReply *notifiedReply);
    void cancelObserve(const QUrl &url);
    void disconnect();

    QCoapResourceDiscoveryReply *discover(QtCoap::MulticastGroup group = QtCoap::MulticastGroup::AllCoapNodesIPv4,
                                          int port = QtCoap::DefaultPort,
                                          const QString &discoveryPath = QStringLiteral("/.well-known/core"));
    QCoapResourceDiscoveryReply *discover(const QUrl &baseUrl,
                                          const QString &discoveryPath = QStringLiteral("/.well-known/core"));

    void setSecurityConfiguration(const QCoapSecurityConfiguration &configuration);
    void setBlockSize(quint16 blockSize);
    void setSocketOption(QAbstractSocket::SocketOption option, const QVariant &value);
    void setMaximumServerResponseDelay(uint responseDelay);
    void setAckTimeout(uint ackTimeout);
    void setAckRandomFactor(double ackRandomFactor);
    void setMaximumRetransmitCount(uint maximumRetransmitCount);
    void setMinimumTokenSize(int tokenSize);

Q_SIGNALS:
    /*!
        This signal is emitted when the exchange of \a reply ends, after QCoapReply::finished().
    */
    void finished(QCoapReply *reply) { emitSignal(&QCoapClient::finished, reply); }
    /*!
        This signal is emitted for each response \a message that \a sender sends to the multicast request of
        \a reply.
    */
    void responseToMulticastReceived(QCoapReply *reply, const QCoapMessage &message, const QHostAddress &sender) {
        emitSignal(&QCoapClient::responseToMulticastReceived, reply, message, sender);
    }
    /*!
        This signal is emitted when the exchange of \a reply fails with \a error. \a reply is null for a failure
        that belongs to no exchange, such as a socket that cannot be bound.
    */
    void error(QCoapReply *reply, QtCoap::Error error) { emitSignal(&QCoapClient::error, reply, error); }

private:
    friend struct QCoapClientPrivate;
    friend class QCoapReply;

    std::unique_ptr<QCoapClientPrivate> d;
};
