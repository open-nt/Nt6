// MIT License - see LICENSE
#pragma once

#include <QtCore/qbytearrayview.h>
#include <QtCore/qstring.h>
#include <QtGrpc/qgrpccalloptions.h>
#include <QtGrpc/qgrpcchanneloptions.h>
#include <QtGrpc/qtgrpcnamespace.h>

#include <memory>

class QAbstractProtobufSerializer;
class QGrpcOperationContext;

class QAbstractGrpcChannel {
public:
    virtual ~QAbstractGrpcChannel();
    QAbstractGrpcChannel(const QAbstractGrpcChannel &) = delete;
    QAbstractGrpcChannel &operator=(const QAbstractGrpcChannel &) = delete;

    virtual std::shared_ptr<QAbstractProtobufSerializer> serializer() const = 0;

    const QGrpcChannelOptions &channelOptions() const & noexcept { return m_options; }
    void setChannelOptions(const QGrpcChannelOptions &options);

protected:
    QAbstractGrpcChannel();
    explicit QAbstractGrpcChannel(const QGrpcChannelOptions &options);

    virtual void call(QGrpcOperationContext *operationContext) = 0;
    virtual void serverStream(QGrpcOperationContext *operationContext) = 0;
    virtual void clientStream(QGrpcOperationContext *operationContext) = 0;
    virtual void bidiStream(QGrpcOperationContext *operationContext) = 0;

private:
    friend class QGrpcClientBase;
    std::shared_ptr<QGrpcOperationContext> makeContext(QtGrpc::RpcType type, QLatin1StringView service,
                                                       QLatin1StringView method, QByteArrayView argument,
                                                       const QGrpcCallOptions &options);
    void dispatch(QGrpcOperationContext *operationContext);

    QGrpcChannelOptions m_options;
};
