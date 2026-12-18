// MIT License - see LICENSE
#pragma once

#include <QtCore/qbytearray.h>
#include <QtCore/qbytearrayview.h>
#include <QtCore/qhash.h>
#include <QtCore/qobject.h>
#include <QtCore/qstring.h>
#include <QtGrpc/qgrpccalloptions.h>
#include <QtGrpc/qgrpcstatus.h>
#include <QtGrpc/qtgrpcnamespace.h>

#include <memory>

class QAbstractProtobufSerializer;

class QGrpcOperationContext final : public QObject {
    Q_OBJECT
public:
    ~QGrpcOperationContext() override;

    QLatin1StringView method() const noexcept { return QLatin1StringView(m_method); }
    QLatin1StringView service() const noexcept { return QLatin1StringView(m_service); }
    QByteArrayView argument() const noexcept { return m_argument; }
    const QGrpcCallOptions &callOptions() const & noexcept { return m_options; }
    QtGrpc::RpcType type() const noexcept { return m_type; }

    const QHash<QByteArray, QByteArray> &serverMetadata() const & noexcept { return m_serverMetadata; }
    void setServerMetadata(const QHash<QByteArray, QByteArray> &metadata);

    std::shared_ptr<const QAbstractProtobufSerializer> serializer() const noexcept { return m_serializer; }

Q_SIGNALS:
    void finished(const QGrpcStatus &status);
    void messageReceived(const QByteArray &data);
    void cancelRequested();
    void writeMessageRequested(const QByteArray &data);
    void writesDoneRequested();

private:
    friend class QAbstractGrpcChannel;
    QGrpcOperationContext(QLatin1StringView method, QLatin1StringView service, QByteArrayView argument,
                          const QGrpcCallOptions &options, std::shared_ptr<QAbstractProtobufSerializer> serializer,
                          QtGrpc::RpcType type);

    QByteArray m_method;
    QByteArray m_service;
    QByteArray m_argument;
    QGrpcCallOptions m_options;
    std::shared_ptr<QAbstractProtobufSerializer> m_serializer;
    QtGrpc::RpcType m_type;
    QHash<QByteArray, QByteArray> m_serverMetadata;
};
