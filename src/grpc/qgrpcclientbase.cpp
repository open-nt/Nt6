// MIT License - see LICENSE
#include <QtCore/qdebug.h>
#include <QtGrpc/qgrpcclientbase.h>
#include <QtGrpc/qgrpcoperationcontext.h>
#include <QtProtobuf/qabstractprotobufserializer.h>
#include <QtProtobuf/qprotobufmessage.h>

/*!
    \class QGrpcClientBase
    \inmodule NtGrpc
    \since 6.5
    \brief The QGrpcClientBase class is the base of the gRPC clients that \c ntgrpcgen generates.

    A generated client, \c{<package>::<Service>::Client}, has a method for each method of the service, which
    serializes its argument and starts the call through the protected functions of this class. Attach a channel
    before calling:

    \code
    helloworld::Greeter::Client client;
    client.attachChannel(std::make_shared<QGrpcHttp2Channel>(QUrl("http://localhost:50051")));
    helloworld::HelloRequest request;
    request.setName("Nt");
    std::unique_ptr<QGrpcCallReply> reply = client.SayHello(request);
    \endcode

    \differences
    channel is not a property. The thread of a channel is not checked.
    \enddifferences

    \sa QAbstractGrpcChannel, QGrpcOperation
*/

/*!
    Constructs a client of \a service, the full name of the service such as \c helloworld.Greeter, with \a parent.
*/
QGrpcClientBase::QGrpcClientBase(QLatin1StringView service, QObject *parent)
    : QObject(parent), m_service(service.data(), service.size()) {}

/*!
    Destroys the client. Operations that it started go on.
*/
QGrpcClientBase::~QGrpcClientBase() = default;

/*!
    Attaches \a channel to the client, for the calls made after this, and returns \c true; returns \c false if
    \a channel is null.

    \sa channel()
*/
bool QGrpcClientBase::attachChannel(std::shared_ptr<QAbstractGrpcChannel> channel) {
    if (!channel)
        return false;
    if (channel == m_channel)
        return true;
    m_channel = std::move(channel);
    channelChanged();
    return true;
}

/*!
    \fn std::shared_ptr<QAbstractGrpcChannel> QGrpcClientBase::channel() const

    Returns the attached channel, or null.

    \sa attachChannel()
*/

/*!
    \fn void QGrpcClientBase::channelChanged()
    \since 6.7

    This signal is emitted when a new channel is attached.
*/

std::shared_ptr<QGrpcOperationContext> QGrpcClientBase::start(QtGrpc::RpcType type, QLatin1StringView method,
                                                              const QProtobufMessage &arg,
                                                              const QGrpcCallOptions &options) {
    if (!m_channel) {
        qWarning("QGrpcClientBase: no channel is attached");
        return nullptr;
    }
    const std::shared_ptr<QAbstractProtobufSerializer> serializer = m_channel->serializer();
    if (!serializer) {
        qWarning("QGrpcClientBase: the channel has no serializer");
        return nullptr;
    }
    const QByteArray data = arg.serialize(serializer.get());
    return m_channel->makeContext(type, QLatin1StringView(m_service), method, data, options);
}

/*!
    Starts a unary call of \a method with \a arg and \a options, and returns its reply; returns null if no channel
    is attached.
*/
std::unique_ptr<QGrpcCallReply> QGrpcClientBase::call(QLatin1StringView method, const QProtobufMessage &arg,
                                                      const QGrpcCallOptions &options) {
    std::shared_ptr<QGrpcOperationContext> context = start(QtGrpc::RpcType::UnaryCall, method, arg, options);
    if (!context)
        return nullptr;
    std::unique_ptr<QGrpcCallReply> reply(new QGrpcCallReply(context));
    m_channel->dispatch(context.get());
    return reply;
}

/*!
    Starts a server stream of \a method with \a arg and \a options; returns null if no channel is attached.
*/
std::unique_ptr<QGrpcServerStream> QGrpcClientBase::serverStream(QLatin1StringView method, const QProtobufMessage &arg,
                                                                 const QGrpcCallOptions &options) {
    std::shared_ptr<QGrpcOperationContext> context = start(QtGrpc::RpcType::ServerStreaming, method, arg, options);
    if (!context)
        return nullptr;
    std::unique_ptr<QGrpcServerStream> stream(new QGrpcServerStream(context));
    m_channel->dispatch(context.get());
    return stream;
}

/*!
    Starts a client stream of \a method whose first message is \a arg, with \a options; returns null if no channel
    is attached.
*/
std::unique_ptr<QGrpcClientStream> QGrpcClientBase::clientStream(QLatin1StringView method, const QProtobufMessage &arg,
                                                                 const QGrpcCallOptions &options) {
    std::shared_ptr<QGrpcOperationContext> context = start(QtGrpc::RpcType::ClientStreaming, method, arg, options);
    if (!context)
        return nullptr;
    std::unique_ptr<QGrpcClientStream> stream(new QGrpcClientStream(context));
    m_channel->dispatch(context.get());
    return stream;
}

/*!
    Starts a bidirectional stream of \a method whose first message is \a arg, with \a options; returns null if no
    channel is attached.
*/
std::unique_ptr<QGrpcBidiStream> QGrpcClientBase::bidiStream(QLatin1StringView method, const QProtobufMessage &arg,
                                                             const QGrpcCallOptions &options) {
    std::shared_ptr<QGrpcOperationContext> context = start(QtGrpc::RpcType::BidiStreaming, method, arg, options);
    if (!context)
        return nullptr;
    std::unique_ptr<QGrpcBidiStream> stream(new QGrpcBidiStream(context));
    m_channel->dispatch(context.get());
    return stream;
}

#include "moc_qgrpcclientbase.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
