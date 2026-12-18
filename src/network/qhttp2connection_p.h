// MIT License - see LICENSE
#pragma once

// An HTTP/2 connection (RFC 9113) over a QIODevice: a QTcpSocket, a QSslSocket that negotiated "h2", or a
// QLocalSocket. It frames, compresses headers (qhpack_p.h), keeps the flow control windows and the states of the
// streams; what the headers and the data mean is up to its user. QNetworkAccessManager uses it as a client, and so
// does QGrpcHttp2Channel; the tests use it as a server too.
//
// The connection and its streams report through callbacks. A callback may delete the connection (with deleteLater()
// or delete) or abort a stream; the connection checks for that after each one. Streams belong to the connection: a
// closed stream is deleted later, so users hold them in a QPointer.

#include <QtCore/qbytearray.h>
#include <QtCore/qhash.h>
#include <QtCore/qlist.h>
#include <QtCore/qobject.h>
#include <QtCore/qpointer.h>
#include <QtCore/qstring.h>
#include <QtNetwork/qhttp2configuration.h>

#include "qhpack_p.h"

#include <functional>

class QIODevice;

namespace QtPrivate {

namespace Http2 {

enum FrameType : quint8 {
    DataFrame = 0,
    HeadersFrame = 1,
    PriorityFrame = 2,
    RstStreamFrame = 3,
    SettingsFrame = 4,
    PushPromiseFrame = 5,
    PingFrame = 6,
    GoAwayFrame = 7,
    WindowUpdateFrame = 8,
    ContinuationFrame = 9
};

enum FrameFlag : quint8 {
    EndStreamFlag = 0x1,
    AckFlag = 0x1,
    EndHeadersFlag = 0x4,
    PaddedFlag = 0x8,
    PriorityFlag = 0x20
};

enum ErrorCode : quint32 {
    NoError = 0,
    ProtocolError = 1,
    InternalError = 2,
    FlowControlError = 3,
    SettingsTimeout = 4,
    StreamClosed = 5,
    FrameSizeError = 6,
    RefusedStream = 7,
    Cancel = 8,
    CompressionError = 9,
    ConnectError = 10,
    EnhanceYourCalm = 11,
    InadequateSecurity = 12,
    Http11Required = 13
};

enum Setting : quint16 {
    HeaderTableSize = 1,
    EnablePush = 2,
    MaxConcurrentStreams = 3,
    InitialWindowSize = 4,
    MaxFrameSize = 5,
    MaxHeaderListSize = 6
};

// The client connection preface, PRI * HTTP/2.0, that starts every connection.
extern const char kPreface[24];

// A readable name of an error code, for messages.
QString errorName(quint32 code);

} // namespace Http2

class Http2Connection;

class Http2Stream : public QObject {
public:
    enum class State { Idle, Open, HalfClosedLocal, HalfClosedRemote, Closed };

    ~Http2Stream() override;

    // The stream's identifier; 0 for a stream of a client whose headers have not been sent yet.
    quint32 id() const { return m_id; }
    State state() const { return m_state; }
    Http2Connection *connection() const { return m_connection; }

    // Sends a header block: the request or response headers first, then optionally trailers. With `endStream` the
    // stream ends on this side. On a client whose peer allows no more concurrent streams, the first headers wait
    // until another stream closes. Trailers sent while data is still waiting for the window go after that data.
    // Returns false if the stream can no longer send.
    bool sendHeaders(const Hpack::HeaderList &headers, bool endStream);
    // Queues `data` for DATA frames, sent as the flow control windows allow; with `endStream` the last frame ends the
    // stream. Returns false if the stream can no longer send.
    bool sendData(const QByteArray &data, bool endStream);
    // Resets the stream with `errorCode`; no callback follows.
    void reset(quint32 errorCode = Http2::Cancel);
    // The number of bytes of data queued and not yet written.
    qint64 pendingData() const { return m_outData.size(); }

    // A header block arrived; `endStream` if the peer ended the stream with it.
    std::function<void(const Hpack::HeaderList &headers, bool endStream)> headersReceived;
    // Data arrived; `endStream` if the peer ended the stream with it (`data` may then be empty).
    std::function<void(const QByteArray &data, bool endStream)> dataReceived;
    // The stream ended abnormally: the peer reset it (`errorCode` is the peer's), the connection failed or closed,
    // or the peer's GOAWAY left it out (RefusedStream: it was not processed and may be retried).
    std::function<void(quint32 errorCode, const QString &text)> errorOccurred;
    // `bytes` bytes of data were written to the device.
    std::function<void(qint64 bytes)> dataWritten;

private:
    friend class Http2Connection;
    explicit Http2Stream(Http2Connection *connection);

    Http2Connection *m_connection;
    quint32 m_id = 0;
    State m_state = State::Idle;
    qint64 m_sendWindow = 65535;
    qint64 m_recvWindow = 65535;
    qint64 m_recvConsumed = 0;
    QByteArray m_outData;
    bool m_outEnd = false;      // END_STREAM goes with the last of m_outData
    bool m_hasTrailers = false; // trailers wait for m_outData to be sent
    Hpack::HeaderList m_trailers;
    Hpack::HeaderList m_openHeaders; // the first headers of a client stream waiting for a free slot
    bool m_openEnd = false;
    bool m_waitingToOpen = false;
};

class Http2Connection : public QObject {
public:
    enum class Role { Client, Server };

    // The connection does not own `device`; it must outlive the connection or be closed first.
    Http2Connection(QIODevice *device, Role role, const QHttp2Configuration &configuration = QHttp2Configuration(),
                    QObject *parent = nullptr);
    ~Http2Connection() override;

    // Sends the preface (a client) and the SETTINGS frame, and starts reading the device.
    void start();

    Role role() const { return m_role; }
    // A new stream of a client; its first sendHeaders() opens it.
    Http2Stream *createStream();
    // True once either side sent GOAWAY or the connection failed: no new streams can be made.
    bool isGoingAway() const { return m_goAwaySent || m_goAwayReceived || m_closed; }
    bool isClosed() const { return m_closed; }
    // The number of streams that are open or half closed, and those waiting for a free slot.
    int activeStreamCount() const { return m_active; }
    int streamCount() const { return int(m_streams.size()) + int(m_waiting.size()); }
    // The peer's SETTINGS_MAX_CONCURRENT_STREAMS.
    quint32 peerMaxConcurrentStreams() const { return m_peerMaxStreams; }

    // Sends GOAWAY with `errorCode`; streams already open go on.
    void goAway(quint32 errorCode = Http2::NoError);
    // Call when the device was closed or failed: every stream fails with `text`, and connectionClosed follows.
    void deviceClosed(const QString &text);

    // A server: a client opened `stream`; its headersReceived follows at once.
    std::function<void(Http2Stream *stream)> newStream;
    // The peer sent GOAWAY.
    std::function<void(quint32 errorCode)> goAwayReceived;
    // The connection is finished: after a protocol error (`errorCode`), or deviceClosed(). The streams have been
    // told already.
    std::function<void(quint32 errorCode, const QString &text)> connectionClosed;

private:
    friend class Http2Stream;

    void onReadyRead();
    void process();
    bool handleFrame(quint8 type, quint8 flags, quint32 streamId, QByteArray payload);
    bool handleHeaderBlock(quint32 streamId, bool endStream);
    bool handleData(quint8 flags, quint32 streamId, const QByteArray &payload);
    bool handleSettings(quint8 flags, quint32 streamId, const QByteArray &payload);
    bool handleWindowUpdate(quint32 streamId, const QByteArray &payload);
    bool handleGoAway(quint32 streamId, const QByteArray &payload);
    bool handleRstStream(quint32 streamId, const QByteArray &payload);

    void writeFrame(quint8 type, quint8 flags, quint32 streamId, const QByteArray &payload = QByteArray());
    void writeHeaderBlock(quint32 streamId, const Hpack::HeaderList &headers, bool endStream);
    void writeRst(quint32 streamId, quint32 errorCode);
    void writeWindowUpdate(quint32 streamId, quint32 increment);

    // Fails the connection: sends GOAWAY, tells every stream, and calls connectionClosed. Returns false.
    bool connectionError(quint32 code, const QString &text);
    // Resets `stream` with `code` (sent to the peer) and tells it. Returns true (the connection goes on).
    bool streamError(Http2Stream *stream, quint32 code, const QString &text);
    void failAll(quint32 code, const QString &text);

    // Opens a stream of a client, or queues it if the peer allows no more; `queued` when it comes from the queue.
    bool openStream(Http2Stream *stream, const Hpack::HeaderList &headers, bool endStream, bool queued = false);
    void activateWaiting();
    void flush();
    void flushStream(Http2Stream *stream);
    void localEnd(Http2Stream *stream);
    void remoteEnd(Http2Stream *stream);
    void closeStream(Http2Stream *stream);
    void forget(Http2Stream *stream); // removes a stream deleted by its user
    void consumed(Http2Stream *stream, qint64 bytes);

    QPointer<QIODevice> m_device;
    Role m_role;
    QHttp2Configuration m_config;
    Hpack::Encoder m_encoder;
    Hpack::Decoder m_decoder;
    QByteArray m_in;
    qsizetype m_inPos = 0;
    bool m_started = false;
    bool m_prefaceSeen = false;  // a server: the client's preface arrived
    bool m_settingsSeen = false; // the peer's first SETTINGS arrived
    bool m_closed = false;
    bool m_goAwaySent = false;
    bool m_goAwayReceived = false;
    bool m_processing = false;
    QList<Http2Stream *> m_all;              // every stream that exists
    QHash<quint32, Http2Stream *> m_streams; // the open and half closed ones
    QList<QPointer<Http2Stream>> m_waiting;  // client streams waiting to open
    int m_active = 0;
    quint32 m_nextStreamId;
    quint32 m_lastPeerStreamId = 0;
    // The block of a HEADERS frame continued by CONTINUATION frames.
    quint32 m_continuationStream = 0;
    bool m_continuationEnd = false;
    QByteArray m_headerBlock;
    // Peer settings.
    quint32 m_peerMaxStreams = 100;
    qint64 m_peerInitialWindow = 65535;
    quint32 m_peerMaxFrame = 16384;
    // Flow control of the connection.
    qint64 m_sendWindow = 65535;
    qint64 m_recvWindow = 65535;
    qint64 m_recvConsumed = 0;
};

} // namespace QtPrivate
