// MIT License - see LICENSE
#pragma once

#include <QtGrpc/qgrpcoperation.h>

class QGrpcServerStream final : public QGrpcOperation {
    Q_OBJECT
public:
    ~QGrpcServerStream() override;

Q_SIGNALS:
    void messageReceived();

private:
    friend class QGrpcClientBase;
    explicit QGrpcServerStream(std::shared_ptr<QGrpcOperationContext> operationContext, QObject *parent = nullptr);
    void messageArrived() override;
};

class QGrpcClientStream final : public QGrpcOperation {
    Q_OBJECT
public:
    ~QGrpcClientStream() override;

public Q_SLOTS:
    void writeMessage(const QProtobufMessage &message);
    void writesDone();

private:
    friend class QGrpcClientBase;
    explicit QGrpcClientStream(std::shared_ptr<QGrpcOperationContext> operationContext, QObject *parent = nullptr);
};

class QGrpcBidiStream final : public QGrpcOperation {
    Q_OBJECT
public:
    ~QGrpcBidiStream() override;

Q_SIGNALS:
    void messageReceived();

public Q_SLOTS:
    void writeMessage(const QProtobufMessage &message);
    void writesDone();

private:
    friend class QGrpcClientBase;
    explicit QGrpcBidiStream(std::shared_ptr<QGrpcOperationContext> operationContext, QObject *parent = nullptr);
    void messageArrived() override;
};
