// MIT License - see LICENSE
//
// Overview page about Nt GRPC for the NDoc documentation. This file holds only a documentation comment and is not
// part of the library.

/*!
    \page nt-grpc.html
    \title Using Nt GRPC
    \ingroup guides
    \brief gRPC clients over HTTP/2, generated from the services of .proto files.

    Nt GRPC is the client side of Qt GRPC. \c ntgrpcgen reads the \c service definitions of \c .proto files and
    writes a client class for each; the messages are the classes of \l{Using Nt Protobuf}{Nt Protobuf}. Calls go
    over QGrpcHttp2Channel, on the HTTP/2 of Nt Network, which is written in Nt: building needs neither \c protoc,
    gRPC nor nghttp2.

    \section1 Building

    \c qt_add_protobuf() generates the messages and \c qt_add_grpc() the clients, into the same target:

    \code
    find_package(Nt6 REQUIRED COMPONENTS Grpc)   # or find_package(Qt6 COMPONENTS Protobuf Grpc)

    qt_add_protobuf(greeter_client
        PROTO_FILES proto/helloworld.proto
        PROTO_INCLUDES proto)
    qt_add_grpc(greeter_client CLIENT
        PROTO_FILES proto/helloworld.proto
        PROTO_INCLUDES proto)
    target_link_libraries(app PRIVATE greeter_client)
    \endcode

    Each \c file.proto gives \c file_client.grpc.qpb.h and \c file_client.grpc.qpb.cpp next to \c file.qpb.h.
    \c nt_add_grpc() is the same function under the name of Nt, and the generator can be run by hand:

    \code
    ntgrpcgen -I proto --output-dir generated proto/helloworld.proto
    \endcode

    \section1 The Generated Client

    For

    \code
    syntax = "proto3";
    package helloworld;

    message HelloRequest { string name = 1; }
    message HelloReply { string message = 1; }

    service Greeter {
      rpc SayHello (HelloRequest) returns (HelloReply);
      rpc SayHelloStream (HelloRequest) returns (stream HelloReply);
      rpc CollectHellos (stream HelloRequest) returns (HelloReply);
      rpc Chat (stream HelloRequest) returns (stream HelloReply);
    }
    \endcode

    the generator writes \c helloworld::Greeter::Client, a QGrpcClientBase with one method for each \c rpc. Each
    takes the request, or the first request of a client stream, and optional QGrpcCallOptions, and returns the
    operation as a \c std::unique_ptr: QGrpcCallReply for \c SayHello, QGrpcServerStream for \c SayHelloStream,
    QGrpcClientStream for \c CollectHellos and QGrpcBidiStream for \c Chat.

    \section1 Calling

    Attach a channel, call, and read the response when the call finishes:

    \code
    helloworld::Greeter::Client client;
    client.attachChannel(std::make_shared<QGrpcHttp2Channel>(QUrl("http://localhost:50051")));

    helloworld::HelloRequest request;
    request.setName("Nt");
    std::unique_ptr<QGrpcCallReply> reply = client.SayHello(request);
    const auto *replyPtr = reply.get();
    QObject::connect(replyPtr, &QGrpcCallReply::finished, replyPtr,
                     [reply = std::move(reply)](const QGrpcStatus &status) {
                         if (const auto response = reply->read<helloworld::HelloReply>())
                             qDebug() << response->message();
                         else
                             qDebug() << "failed:" << status;
                     },
                     Qt::SingleShotConnection);
    \endcode

    A stream from the server emits QGrpcServerStream::messageReceived() for each message. A stream to the server
    sends its first message with the call, the others with \c writeMessage(), and ends with \c writesDone():

    \code
    auto chat = client.Chat(first);
    QObject::connect(chat.get(), &QGrpcBidiStream::messageReceived, chat.get(), [s = chat.get()] {
        qDebug() << s->read<helloworld::HelloReply>()->message();
    });
    chat->writeMessage(second);
    chat->writesDone();
    \endcode

    QGrpcOperation::cancel() stops a call, and destroying an operation that has not finished cancels it too.

    \section1 Channels

    QGrpcHttp2Channel connects to the server of its URL with the first call and carries every call of the channel
    as a stream of one HTTP/2 connection. \c http uses HTTP/2 without TLS, \c https uses TLS, where the server must
    accept \c h2 in ALPN, and \c{unix:/path} connects to a Unix domain socket. A failed connection fails its calls
    with QtGrpc::StatusCode::Unavailable, and the next call connects again; after a GOAWAY from the server, new calls
    go on a new connection.

    QGrpcChannelOptions set what applies to every call: a deadline, metadata, TLS and the format of the messages,
    binary or JSON:

    \code
    QGrpcChannelOptions options;
    options.setDeadlineTimeout(std::chrono::seconds(5))
        .setMetadata({{"authorization", "Bearer " + token}})
        .setSerializationFormat(QtGrpc::SerializationFormat::Json);
    \endcode

    QGrpcCallOptions override them for one call. A call whose deadline passes ends with
    QtGrpc::StatusCode::DeadlineExceeded; the server learns the deadline from \c grpc-timeout.

    \section1 Differences from Qt GRPC

    \list
        \li Only clients: there is no server, and no QML.
        \li Messages are not compressed, and a compressed message from the server fails the call.
        \li Metadata is a QHash with one value per key, as in Qt 6.8.
        \li The HTTP/2 connection uses the default QHttp2Configuration, and the names of \c http and \c https
            hosts are looked up synchronously when the channel connects.
    \endlist

    \sa QGrpcHttp2Channel, QGrpcClientBase, {Using Nt Protobuf}
*/
