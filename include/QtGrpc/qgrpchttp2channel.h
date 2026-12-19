// MIT License - see LICENSE
#pragma once

#include <QtCore/qurl.h>
#include <QtGrpc/qabstractgrpcchannel.h>

#include <memory>

namespace QtPrivate {
class GrpcHttp2Channel;
}

class QGrpcHttp2Channel final : public QAbstractGrpcChannel {
public:
    explicit QGrpcHttp2Channel(const QUrl &hostUri);
    QGrpcHttp2Channel(const QUrl &hostUri, const QGrpcChannelOptions &options);
    ~QGrpcHttp2Channel() override;

    QUrl hostUri() const noexcept;
    std::shared_ptr<QAbstractProtobufSerializer> serializer() const override;

private:
    void call(QGrpcOperationContext *operationContext) override;
    void serverStream(QGrpcOperationContext *operationContext) override;
    void clientStream(QGrpcOperationContext *operationContext) override;
    void bidiStream(QGrpcOperationContext *operationContext) override;

    std::unique_ptr<QtPrivate::GrpcHttp2Channel> d;
};
