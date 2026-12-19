// MIT License - see LICENSE
#pragma once

#include <QtCore/qobject.h>
#include <QtCore/qstring.h>
#include <QtGrpc/qabstractgrpcchannel.h>
#include <QtGrpc/qgrpccalloptions.h>
#include <QtGrpc/qgrpccallreply.h>
#include <QtGrpc/qgrpcstream.h>

#include <memory>

class QProtobufMessage;

class QGrpcClientBase : public QObject {
    Q_OBJECT
public:
    ~QGrpcClientBase() override;

    bool attachChannel(std::shared_ptr<QAbstractGrpcChannel> channel);
    std::shared_ptr<QAbstractGrpcChannel> channel() const noexcept { return m_channel; }

Q_SIGNALS:
    void channelChanged();

protected:
    explicit QGrpcClientBase(QLatin1StringView service, QObject *parent = nullptr);

    std::unique_ptr<QGrpcCallReply> call(QLatin1StringView method, const QProtobufMessage &arg,
                                         const QGrpcCallOptions &options);
    std::unique_ptr<QGrpcServerStream> serverStream(QLatin1StringView method, const QProtobufMessage &arg,
                                                    const QGrpcCallOptions &options);
    std::unique_ptr<QGrpcClientStream> clientStream(QLatin1StringView method, const QProtobufMessage &arg,
                                                    const QGrpcCallOptions &options);
    std::unique_ptr<QGrpcBidiStream> bidiStream(QLatin1StringView method, const QProtobufMessage &arg,
                                                const QGrpcCallOptions &options);

private:
    std::shared_ptr<QGrpcOperationContext> start(QtGrpc::RpcType type, QLatin1StringView method,
                                                 const QProtobufMessage &arg, const QGrpcCallOptions &options);

    QByteArray m_service;
    std::shared_ptr<QAbstractGrpcChannel> m_channel;
};
