// MIT License - see LICENSE
//
// Overview page about Nt WebChannel for the NDoc documentation. This file holds only a documentation comment and is
// not part of the library.

/*!
    \page nt-webchannel.html
    \title Using Nt WebChannel
    \ingroup guides
    \brief Using QObjects from JavaScript: a web page in a browser, or any JavaScript, talking to a program through
    QWebChannel.

    Nt WebChannel publishes QObjects to clients written in JavaScript. A client reads and writes their properties,
    calls their slots and invokable methods, connects to their signals and reads their enumerations, as if the
    objects were its own. Link with \c Nt::WebChannel (or \c Qt6::WebChannel); \c Nt::WebChannelQuick
    (\c Qt6::WebChannelQuick) adds \c{import QtWebChannel} for QML.

    \section1 Publishing objects

    A QWebChannel holds the objects, each under an identifier, and serves one client per transport:

    \code
    class Backend : public QObject {
        Q_OBJECT
        Q_PROPERTY(int value READ value WRITE setValue NOTIFY valueChanged)
    public:
        Q_INVOKABLE int compute(int a, int b) const { return a * b; }
        // ...
    signals:
        void valueChanged(int value);
    };

    Backend backend;
    QWebChannel channel;
    channel.registerObject(QStringLiteral("backend"), &backend);
    \endcode

    \section1 A transport over a WebSocket

    The channel talks to its clients through QWebChannelAbstractTransport, which carries JSON messages. Over a
    WebSocket, which a browser opens to the program, a transport and a server are a few lines with Nt WebSockets:

    \code
    class WebSocketTransport : public QWebChannelAbstractTransport {
    public:
        explicit WebSocketTransport(QWebSocket *socket) : QWebChannelAbstractTransport(socket), m_socket(socket) {
            connect(socket, &QWebSocket::textMessageReceived, this, [this](const QString &text) {
                emit messageReceived(QJsonDocument::fromJson(text.toUtf8()).object(), this);
            });
        }
        void sendMessage(const QJsonObject &message) override {
            m_socket->sendTextMessage(QString::fromUtf8(QJsonDocument(message).toJson(QJsonDocument::Compact)));
        }
    private:
        QWebSocket *m_socket;
    };

    QWebSocketServer server(QStringLiteral("backend"), QWebSocketServer::NonSecureMode);
    server.listen(QHostAddress::LocalHost, 12345);
    QObject::connect(&server, &QWebSocketServer::newConnection, [&] {
        QWebSocket *socket = server.nextPendingConnection();
        channel.connectTo(new WebSocketTransport(socket));
    });
    \endcode

    The transport is a child of the socket, so it goes when the client does, and the channel forgets it.

    \section1 The client

    The client loads \c qwebchannel.js. The library holds it as the resource \c{:/qtwebchannel/qwebchannel.js},
    where Qt keeps its own; serve it with the page, or copy it next to the page. It speaks the protocol of Qt
    WebChannel and has the same API, so pages written for Qt work unchanged:

    \code
    <script src="qwebchannel.js"></script>
    <script>
    var socket = new WebSocket("ws://localhost:12345");
    socket.onopen = function() {
        new QWebChannel(socket, function(channel) {
            var backend = channel.objects.backend;
            backend.valueChanged.connect(function(value) { console.log("value is now", value); });
            backend.value = 5;                                // sets the property
            backend.compute(6, 7, function(result) {          // calls the method; the result comes later
                console.log(result);
            });
            backend.compute(2, 3).then(function(result) {     // or, without a callback, a promise
                console.log(result);
            });
        });
    };
    </script>
    \endcode

    Property values are cached in the client and kept up to date: each change is sent with the notify signal,
    which the client emits after it has updated the value. A QObject that a method returns or a signal carries
    becomes an object in the client too, and can be passed back to the program as an argument.

    \section1 QML

    With Nt WebChannel Quick, a document publishes its own objects, each under its attached \c{WebChannel.id}:

    \code
    import QtQml
    import QtWebChannel

    QtObject {
        property QtObject backend: QtObject {
            WebChannel.id: "backend"
            property int count: 0
        }
        property var channel: WebChannel {
            registeredObjects: [backend]
        }
    }
    \endcode

    The transports are made in C++ and handed to \c{channel.connectTo()} or listed in \c transports.

    \section1 Differences from Qt

    Objects are registered before clients initialize, as in Qt. Dynamic properties are published, which is how the
    properties declared in QML reach the client; functions declared in QML are not published. There is no
    QWebEngine integration, as there is no Nt WebEngine.

    \sa QWebChannel, QWebChannelAbstractTransport, QQmlWebChannel
*/
