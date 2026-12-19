// MIT License - see LICENSE
#pragma once

#include <QtCore/qbytearray.h>
#include <QtCore/qhash.h>
#include <QtGrpc/qgrpcserializationformat.h>
#ifndef QT_NO_SSL
#include <QtNetwork/qsslconfiguration.h>
#endif

#include <chrono>
#include <optional>

class QGrpcChannelOptions {
public:
    QGrpcChannelOptions() = default;

    std::optional<std::chrono::milliseconds> deadlineTimeout() const noexcept { return m_timeout; }
    QGrpcChannelOptions &setDeadlineTimeout(std::chrono::milliseconds timeout);

    const QHash<QByteArray, QByteArray> &metadata() const & noexcept { return m_metadata; }
    QGrpcChannelOptions &setMetadata(const QHash<QByteArray, QByteArray> &metadata);

    QGrpcSerializationFormat serializationFormat() const { return m_format; }
    QGrpcChannelOptions &setSerializationFormat(const QGrpcSerializationFormat &format);

#ifndef QT_NO_SSL
    std::optional<QSslConfiguration> sslConfiguration() const { return m_ssl; }
    QGrpcChannelOptions &setSslConfiguration(const QSslConfiguration &sslConfiguration);
#endif

private:
    std::optional<std::chrono::milliseconds> m_timeout;
    QHash<QByteArray, QByteArray> m_metadata;
    QGrpcSerializationFormat m_format;
#ifndef QT_NO_SSL
    std::optional<QSslConfiguration> m_ssl;
#endif
};
