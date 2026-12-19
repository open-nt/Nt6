// MIT License - see LICENSE
#include <QtGrpc/qgrpccalloptions.h>
#include <QtGrpc/qgrpcchanneloptions.h>
#include <QtGrpc/qgrpcserializationformat.h>
#include <QtProtobuf/qprotobufjsonserializer.h>
#include <QtProtobuf/qprotobufserializer.h>

/*!
    \class QGrpcCallOptions
    \inmodule NtGrpc
    \since 6.5
    \brief The QGrpcCallOptions class holds the options of one gRPC call: a deadline and metadata.

    Pass call options to a method of a generated client. They take precedence over the QGrpcChannelOptions of the
    channel: a deadline set here replaces the channel's, and metadata here is added to the channel's, replacing the
    values of the same keys.

    \code
    QGrpcCallOptions options;
    options.setDeadlineTimeout(std::chrono::seconds(2)).setMetadata({{"x-request-id", "42"}});
    auto reply = client.SayHello(request, options);
    \endcode

    \differences
    The metadata is a QHash of one value per key, as in Qt 6.8.
    \enddifferences

    \sa QGrpcChannelOptions
*/

/*!
    \fn QGrpcCallOptions::QGrpcCallOptions()

    Constructs call options with no deadline and no metadata.
*/

/*!
    \fn void QGrpcCallOptions::swap(QGrpcCallOptions &other)

    Swaps these options with \a other.
*/

/*!
    \fn std::optional<std::chrono::milliseconds> QGrpcCallOptions::deadlineTimeout() const
    \since 6.6

    Returns the time that the call may take, or \c std::nullopt if none was set.

    \sa setDeadlineTimeout()
*/

/*!
    \since 6.6

    Sets the time that the call may take to \a timeout and returns these options. It is sent to the server as
    \c grpc-timeout, and when it passes the call ends with QtGrpc::StatusCode::DeadlineExceeded.

    \sa deadlineTimeout()
*/
QGrpcCallOptions &QGrpcCallOptions::setDeadlineTimeout(std::chrono::milliseconds timeout) {
    m_timeout = timeout;
    return *this;
}

/*!
    \fn const QHash<QByteArray, QByteArray> &QGrpcCallOptions::metadata() const

    Returns the metadata sent with the call.

    \sa setMetadata()
*/

/*!
    Sets the metadata sent with the call, as header fields, to \a metadata and returns these options. Keys are sent
    in lower case; a key ending in \c{-bin} holds binary data, which must be base64 encoded already.

    \sa metadata()
*/
QGrpcCallOptions &QGrpcCallOptions::setMetadata(const QHash<QByteArray, QByteArray> &metadata) {
    m_metadata = metadata;
    return *this;
}

/*!
    \class QGrpcChannelOptions
    \inmodule NtGrpc
    \since 6.5
    \brief The QGrpcChannelOptions class holds the options of a gRPC channel.

    The options apply to every call on the channel: a deadline and metadata (which QGrpcCallOptions can override),
    the serialization format of the messages, and the TLS configuration for an \c https channel.

    \code
    QGrpcChannelOptions options;
    options.setMetadata({{"authorization", "Bearer " + token}})
        .setSerializationFormat(QtGrpc::SerializationFormat::Json);
    auto channel = std::make_shared<QGrpcHttp2Channel>(QUrl("http://localhost:50051"), options);
    \endcode

    \differences
    The metadata is a QHash of one value per key, as in Qt 6.8. There are no HTTP/2 or filtering options.
    \enddifferences

    \sa QGrpcHttp2Channel, QGrpcCallOptions
*/

/*!
    \fn QGrpcChannelOptions::QGrpcChannelOptions()

    Constructs channel options with no deadline, no metadata and the default serialization format.
*/

/*!
    \fn std::optional<std::chrono::milliseconds> QGrpcChannelOptions::deadlineTimeout() const
    \since 6.6

    Returns the time that each call may take, or \c std::nullopt if none was set.

    \sa setDeadlineTimeout()
*/

/*!
    \since 6.6

    Sets the time that each call may take to \a timeout and returns these options.

    \sa deadlineTimeout(), QGrpcCallOptions::setDeadlineTimeout()
*/
QGrpcChannelOptions &QGrpcChannelOptions::setDeadlineTimeout(std::chrono::milliseconds timeout) {
    m_timeout = timeout;
    return *this;
}

/*!
    \fn const QHash<QByteArray, QByteArray> &QGrpcChannelOptions::metadata() const

    Returns the metadata sent with every call.

    \sa setMetadata()
*/

/*!
    Sets the metadata sent with every call to \a metadata and returns these options.

    \sa metadata(), QGrpcCallOptions::setMetadata()
*/
QGrpcChannelOptions &QGrpcChannelOptions::setMetadata(const QHash<QByteArray, QByteArray> &metadata) {
    m_metadata = metadata;
    return *this;
}

/*!
    \fn QGrpcSerializationFormat QGrpcChannelOptions::serializationFormat() const
    \since 6.8

    Returns the serialization format of the messages.

    \sa setSerializationFormat()
*/

/*!
    \since 6.8

    Sets the serialization format of the messages to \a format and returns these options.

    \sa serializationFormat()
*/
QGrpcChannelOptions &QGrpcChannelOptions::setSerializationFormat(const QGrpcSerializationFormat &format) {
    m_format = format;
    return *this;
}

#ifndef QT_NO_SSL
/*!
    \fn std::optional<QSslConfiguration> QGrpcChannelOptions::sslConfiguration() const

    Returns the TLS configuration of the channel, or \c std::nullopt if none was set.

    \sa setSslConfiguration()
*/

/*!
    Sets the TLS configuration of the channel to \a sslConfiguration and returns these options. With it, a channel
    uses TLS whatever the scheme of its URL. Its allowed next protocols are replaced by \c h2.

    \sa sslConfiguration()
*/
QGrpcChannelOptions &QGrpcChannelOptions::setSslConfiguration(const QSslConfiguration &sslConfiguration) {
    m_ssl = sslConfiguration;
    return *this;
}
#endif

/*!
    \class QGrpcSerializationFormat
    \inmodule NtGrpc
    \since 6.8
    \brief The QGrpcSerializationFormat class names the format of the messages of a gRPC channel.

    A format is a suffix of the content type, \c{application/grpc+<suffix>}, and the serializer that writes and
    reads the messages. The predefined formats are the binary Protocol Buffers format and its JSON mapping; a
    custom format pairs any suffix with any QAbstractProtobufSerializer.

    \sa QGrpcChannelOptions::setSerializationFormat()
*/

/*!
    Constructs the predefined \a format.
*/
QGrpcSerializationFormat::QGrpcSerializationFormat(QtGrpc::SerializationFormat format) {
    switch (format) {
    case QtGrpc::SerializationFormat::Json:
        m_suffix = "json";
        m_serializer = std::make_shared<QProtobufJsonSerializer>();
        break;
    case QtGrpc::SerializationFormat::Protobuf:
        m_suffix = "proto";
        m_serializer = std::make_shared<QProtobufSerializer>();
        break;
    case QtGrpc::SerializationFormat::Default:
        m_serializer = std::make_shared<QProtobufSerializer>();
        break;
    }
}

/*!
    Constructs a custom format, with the content type \c{application/grpc+}\a suffix (or \c{application/grpc} if
    \a suffix is empty) and \a serializer.
*/
QGrpcSerializationFormat::QGrpcSerializationFormat(QByteArrayView suffix,
                                                   std::shared_ptr<QAbstractProtobufSerializer> serializer)
    : m_suffix(suffix.data(), suffix.size()), m_serializer(std::move(serializer)) {}

/*!
    \fn QByteArray QGrpcSerializationFormat::suffix() const

    Returns the suffix of the content type, empty for the default format.
*/

/*!
    \fn std::shared_ptr<QAbstractProtobufSerializer> QGrpcSerializationFormat::serializer() const

    Returns the serializer of the format.
*/
