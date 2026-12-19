// MIT License - see LICENSE
#pragma once

#include <QtGrpc/qgrpcoperation.h>

class QGrpcCallReply final : public QGrpcOperation {
    Q_OBJECT
public:
    ~QGrpcCallReply() override;

private:
    friend class QGrpcClientBase;
    explicit QGrpcCallReply(std::shared_ptr<QGrpcOperationContext> operationContext, QObject *parent = nullptr);
};
