// MIT License - see LICENSE
//
// HTTP/2 framing, flow control and stream states (RFC 9113). See qhttp2connection_p.h.

#include "qhttp2connection_p.h"

#include <QtCore/qiodevice.h>
#include <QtCore/qtimer.h>

#include <algorithm>
#include <cstring>
#include <utility>

namespace QtPrivate {

namespace Http2 {

const char kPreface[24] = {'P', 'R', 'I',  ' ',  '*',  ' ',  'H', 'T', 'T',  'P',  '/',  '2',
                           '.', '0', '\r', '\n', '\r', '\n', 'S', 'M', '\r', '\n', '\r', '\n'};

QString errorName(quint32 code) {
    static const char *const names[] = {"NO_ERROR",
                                        "PROTOCOL_ERROR",
                                        "INTERNAL_ERROR",
                                        "FLOW_CONTROL_ERROR",
                                        "SETTINGS_TIMEOUT",
                                        "STREAM_CLOSED",
                                        "FRAME_SIZE_ERROR",
                                        "REFUSED_STREAM",
                                        "CANCEL",
                                        "COMPRESSION_ERROR",
                                        "CONNECT_ERROR",
                                        "ENHANCE_YOUR_CALM",
                                        "INADEQUATE_SECURITY",
                                        "HTTP_1_1_REQUIRED"};
    if (code < sizeof(names) / sizeof(names[0]))
        return QString::fromLatin1(names[code]);
    return QString("error ") + QString::number(code);
}

} // namespace Http2

using State = Http2Stream::State;

namespace {

constexpr qint64 kMaxWindow = 2147483647; // 2^31 - 1
constexpr qint64 kDefaultWindow = 65535;
constexpr qsizetype kMaxHeaderBlock = 1024 * 1024; // compressed, across CONTINUATION frames
constexpr qsizetype kMaxHeaderList = 256 * 1024;   // decoded, as RFC 7541 counts it

quint32 read32(const char *p) {
    return (quint32(quint8(p[0])) << 24) | (quint32(quint8(p[1])) << 16) | (quint32(quint8(p[2])) << 8) |
           quint32(quint8(p[3]));
}

void append32(QByteArray *out, quint32 v) {
    out->append(char(quint8(v >> 24)));
    out->append(char(quint8(v >> 16)));
    out->append(char(quint8(v >> 8)));
    out->append(char(quint8(v)));
}

void append16(QByteArray *out, quint16 v) {
    out->append(char(quint8(v >> 8)));
    out->append(char(quint8(v)));
}

// Calls a callback through a copy, so that the callback may replace or clear itself.
template <typename F, typename... Args> void callBack(const F &f, Args &&...args) {
    if (f) {
        const F copy = f;
        copy(std::forward<Args>(args)...);
    }
}

// Field names of HTTP/2 are lower case (RFC 9113, 8.2.1).
bool validNames(const Hpack::HeaderList &headers) {
    for (const auto &h : headers) {
        if (h.first.isEmpty())
            return false;
        for (const char c : h.first) {
            if ((c >= 'A' && c <= 'Z') || c == ' ' || c == '\r' || c == '\n' || c == '\0')
                return false;
        }
    }
    return true;
}

// Removes the padding of a padded DATA or HEADERS frame. Returns false if it is malformed.
bool stripPadding(quint8 flags, QByteArray *payload) {
    if (!(flags & Http2::PaddedFlag))
        return true;
    if (payload->isEmpty())
        return false;
    const qsizetype pad = quint8(payload->at(0));
    if (pad >= payload->size())
        return false;
    *payload = payload->mid(1, payload->size() - 1 - pad);
    return true;
}

} // namespace

// --- Http2Stream -----------------------------------------------------------------------------------------------------

Http2Stream::Http2Stream(Http2Connection *connection) : QObject(connection), m_connection(connection) {
    connection->m_all.append(this);
}

Http2Stream::~Http2Stream() {
    if (m_connection)
        m_connection->forget(this);
}

bool Http2Stream::sendHeaders(const Hpack::HeaderList &headers, bool endStream) {
    Http2Connection *c = m_connection;
    if (!c || c->m_closed)
        return false;
    if (m_state == State::Idle && !m_waitingToOpen) {
        if (c->m_role != Http2Connection::Role::Client)
            return false;
        return c->openStream(this, headers, endStream);
    }
    if (m_waitingToOpen) { // trailers of a stream that has not opened yet: keep them in order
        if (m_openEnd || m_hasTrailers)
            return false;
        m_trailers = headers;
        m_hasTrailers = true;
        m_outEnd = m_outEnd || endStream;
        return true;
    }
    if (m_state != State::Open && m_state != State::HalfClosedRemote)
        return false;
    if (m_outEnd || m_hasTrailers)
        return false; // already ending
    if (!m_outData.isEmpty()) {
        m_trailers = headers;
        m_hasTrailers = true;
        if (endStream)
            m_outEnd = true;
        return true;
    }
    c->writeHeaderBlock(m_id, headers, endStream);
    if (endStream)
        c->localEnd(this);
    return true;
}

bool Http2Stream::sendData(const QByteArray &data, bool endStream) {
    Http2Connection *c = m_connection;
    if (!c || c->m_closed || m_outEnd || m_hasTrailers)
        return false;
    if (m_state == State::Idle && !m_waitingToOpen)
        return false; // headers come first
    if (m_state == State::HalfClosedLocal || m_state == State::Closed)
        return false;
    m_outData.append(data);
    m_outEnd = endStream;
    if (!m_waitingToOpen)
        c->flushStream(this);
    return true;
}

void Http2Stream::reset(quint32 errorCode) {
    Http2Connection *c = m_connection;
    if (!c)
        return;
    if (m_waitingToOpen) {
        m_waitingToOpen = false;
        m_state = State::Closed;
        c->closeStream(this);
        return;
    }
    if (m_state == State::Closed || m_state == State::Idle)
        return;
    if (!c->m_closed)
        c->writeRst(m_id, errorCode);
    m_state = State::Closed;
    c->closeStream(this);
}

// --- Http2Connection -------------------------------------------------------------------------------------------------

Http2Connection::Http2Connection(QIODevice *device, Role role, const QHttp2Configuration &configuration,
                                 QObject *parent)
    : QObject(parent), m_device(device), m_role(role), m_config(configuration),
      m_nextStreamId(role == Role::Client ? 1 : 2) {
    m_encoder.setHuffman(configuration.huffmanCompressionEnabled());
    // Until the peer acknowledges our SETTINGS it may use the default window, so allow at least that.
    m_recvWindow = std::max<qint64>(kDefaultWindow, qint64(configuration.sessionReceiveWindowSize()));
}

Http2Connection::~Http2Connection() {
    // The streams are children: QObject deletes them after this, when the connection is gone.
    for (Http2Stream *s : std::as_const(m_all))
        s->m_connection = nullptr;
    if (m_device)
        m_device->disconnect(this);
}

void Http2Connection::start() {
    if (m_started || !m_device)
        return;
    m_started = true;
    QObject::connect(m_device.data(), &QIODevice::readyRead, this, [this] { onReadyRead(); });
    if (m_role == Role::Client)
        m_device->write(Http2::kPreface, sizeof(Http2::kPreface));
    QByteArray settings;
    const auto setting = [&settings](quint16 id, quint32 value) {
        append16(&settings, id);
        append32(&settings, value);
    };
    if (m_role == Role::Client)
        setting(Http2::EnablePush, 0);
    setting(Http2::MaxConcurrentStreams, m_config.maxConcurrentStreams());
    setting(Http2::InitialWindowSize, m_config.streamReceiveWindowSize());
    setting(Http2::MaxFrameSize, m_config.maxFrameSize());
    setting(Http2::MaxHeaderListSize, quint32(kMaxHeaderList));
    writeFrame(Http2::SettingsFrame, 0, 0, settings);
    if (qint64(m_config.sessionReceiveWindowSize()) > kDefaultWindow)
        writeWindowUpdate(0, quint32(qint64(m_config.sessionReceiveWindowSize()) - kDefaultWindow));
    activateWaiting(); // streams made before the start
    if (m_device->bytesAvailable() > 0)
        QTimer::singleShot(0, this, [this] { onReadyRead(); });
}

Http2Stream *Http2Connection::createStream() {
    if (m_role != Role::Client || isGoingAway())
        return nullptr;
    return new Http2Stream(this);
}

void Http2Connection::goAway(quint32 errorCode) {
    if (m_closed || m_goAwaySent)
        return;
    m_goAwaySent = true;
    QByteArray payload;
    append32(&payload, m_lastPeerStreamId);
    append32(&payload, errorCode);
    writeFrame(Http2::GoAwayFrame, 0, 0, payload);
}

void Http2Connection::deviceClosed(const QString &text) {
    if (m_closed)
        return;
    QPointer<Http2Connection> guard(this);
    // Data that arrived with the close is still read.
    onReadyRead();
    if (!guard || m_closed)
        return;
    m_closed = true;
    failAll(Http2::ConnectError, text);
    if (guard)
        callBack(connectionClosed, quint32(Http2::ConnectError), text);
}

void Http2Connection::onReadyRead() {
    if (!m_device || m_closed)
        return;
    m_in.append(m_device->readAll());
    if (!m_processing)
        process();
}

void Http2Connection::process() {
    QPointer<Http2Connection> guard(this);
    m_processing = true;
    for (;;) {
        if (!guard)
            return;
        if (m_closed)
            break;
        const qsizetype available = m_in.size() - m_inPos;
        if (m_role == Role::Server && !m_prefaceSeen) {
            const qsizetype n = std::min<qsizetype>(available, qsizetype(sizeof(Http2::kPreface)));
            if (std::memcmp(m_in.constData() + m_inPos, Http2::kPreface, size_t(n)) != 0) {
                connectionError(Http2::ProtocolError, QString("Invalid connection preface"));
                break;
            }
            if (n < qsizetype(sizeof(Http2::kPreface)))
                break;
            m_inPos += n;
            m_prefaceSeen = true;
            continue;
        }
        if (available < 9)
            break;
        const char *h = m_in.constData() + m_inPos;
        const quint32 length = (quint32(quint8(h[0])) << 16) | (quint32(quint8(h[1])) << 8) | quint32(quint8(h[2]));
        const quint8 type = quint8(h[3]);
        const quint8 flags = quint8(h[4]);
        const quint32 streamId = read32(h + 5) & 0x7fffffffU;
        if (length > m_config.maxFrameSize()) {
            connectionError(Http2::FrameSizeError, QString("Frame too large"));
            break;
        }
        if (available < 9 + qsizetype(length))
            break;
        QByteArray payload = m_in.mid(m_inPos + 9, qsizetype(length));
        m_inPos += 9 + qsizetype(length);
        if (!m_settingsSeen && type != Http2::SettingsFrame) {
            connectionError(Http2::ProtocolError, QString("The first frame is not SETTINGS"));
            break;
        }
        if (!handleFrame(type, flags, streamId, std::move(payload)))
            break;
    }
    if (!guard)
        return;
    m_processing = false;
    m_in = m_in.mid(m_inPos);
    m_inPos = 0;
}

bool Http2Connection::handleFrame(quint8 type, quint8 flags, quint32 streamId, QByteArray payload) {
    if (m_continuationStream != 0 && (type != Http2::ContinuationFrame || streamId != m_continuationStream))
        return connectionError(Http2::ProtocolError, QString("Expected CONTINUATION"));
    switch (type) {
    case Http2::DataFrame:
        return handleData(flags, streamId, payload);
    case Http2::HeadersFrame: {
        if (streamId == 0)
            return connectionError(Http2::ProtocolError, QString("HEADERS on stream 0"));
        if (!stripPadding(flags, &payload))
            return connectionError(Http2::ProtocolError, QString("Invalid padding"));
        if (flags & Http2::PriorityFlag) {
            if (payload.size() < 5)
                return connectionError(Http2::FrameSizeError, QString("Invalid HEADERS frame"));
            if ((read32(payload.constData()) & 0x7fffffffU) == streamId)
                return connectionError(Http2::ProtocolError, QString("Stream depends on itself"));
            payload = payload.mid(5);
        }
        m_headerBlock = payload;
        m_continuationEnd = flags & Http2::EndStreamFlag;
        if (!(flags & Http2::EndHeadersFlag)) {
            m_continuationStream = streamId;
            return true;
        }
        return handleHeaderBlock(streamId, m_continuationEnd);
    }
    case Http2::ContinuationFrame:
        if (m_continuationStream == 0 || streamId != m_continuationStream)
            return connectionError(Http2::ProtocolError, QString("Unexpected CONTINUATION"));
        m_headerBlock.append(payload);
        if (m_headerBlock.size() > kMaxHeaderBlock)
            return connectionError(Http2::EnhanceYourCalm, QString("Header block too large"));
        if (!(flags & Http2::EndHeadersFlag))
            return true;
        m_continuationStream = 0;
        return handleHeaderBlock(streamId, m_continuationEnd);
    case Http2::PriorityFrame:
        if (streamId == 0)
            return connectionError(Http2::ProtocolError, QString("PRIORITY on stream 0"));
        if (payload.size() != 5) {
            Http2Stream *s = m_streams.value(streamId);
            if (s)
                return streamError(s, Http2::FrameSizeError, QString("Invalid PRIORITY frame"));
            writeRst(streamId, Http2::FrameSizeError);
        }
        return true;
    case Http2::RstStreamFrame:
        return handleRstStream(streamId, payload);
    case Http2::SettingsFrame:
        return handleSettings(flags, streamId, payload);
    case Http2::PushPromiseFrame:
        return connectionError(Http2::ProtocolError, QString("Server push is not enabled"));
    case Http2::PingFrame:
        if (streamId != 0)
            return connectionError(Http2::ProtocolError, QString("PING on a stream"));
        if (payload.size() != 8)
            return connectionError(Http2::FrameSizeError, QString("Invalid PING frame"));
        if (!(flags & Http2::AckFlag))
            writeFrame(Http2::PingFrame, Http2::AckFlag, 0, payload);
        return true;
    case Http2::GoAwayFrame:
        return handleGoAway(streamId, payload);
    case Http2::WindowUpdateFrame:
        return handleWindowUpdate(streamId, payload);
    default:
        return true; // unknown frame types are ignored
    }
}

bool Http2Connection::handleHeaderBlock(quint32 streamId, bool endStream) {
    Hpack::HeaderList headers;
    const QByteArray block = std::move(m_headerBlock);
    m_headerBlock.clear();
    // The block is decoded even for a stream that is gone: the decoder's table must follow the peer's.
    if (!m_decoder.decode(block, &headers, kMaxHeaderList))
        return connectionError(Http2::CompressionError, QString("Invalid header block"));

    Http2Stream *stream = m_streams.value(streamId);
    if (!stream) {
        const bool peerInitiated = (streamId % 2) == (m_role == Role::Server ? 1U : 0U);
        if (!peerInitiated) {
            if (streamId >= m_nextStreamId)
                return connectionError(Http2::ProtocolError, QString("HEADERS on an idle stream"));
            return true; // a stream that we closed or reset: ignore
        }
        if (m_role == Role::Client)
            return connectionError(Http2::ProtocolError, QString("The server opened a stream"));
        if (streamId <= m_lastPeerStreamId) {
            writeRst(streamId, Http2::StreamClosed);
            return true;
        }
        m_lastPeerStreamId = streamId;
        if (m_goAwaySent) {
            writeRst(streamId, Http2::RefusedStream);
            return true;
        }
        if (quint32(m_active) >= m_config.maxConcurrentStreams()) {
            writeRst(streamId, Http2::RefusedStream);
            return true;
        }
        stream = new Http2Stream(this);
        stream->m_id = streamId;
        stream->m_state = State::Open;
        stream->m_sendWindow = m_peerInitialWindow;
        stream->m_recvWindow = std::max<qint64>(kDefaultWindow, qint64(m_config.streamReceiveWindowSize()));
        m_streams.insert(streamId, stream);
        ++m_active;
        QPointer<Http2Connection> guard(this);
        callBack(newStream, stream);
        if (!guard)
            return false;
        if (m_closed)
            return false;
        if (!m_streams.contains(streamId))
            return true; // reset by the callback
    } else if (stream->m_state != State::Open && stream->m_state != State::HalfClosedLocal) {
        return streamError(stream, Http2::StreamClosed, QString("HEADERS on a closed stream"));
    }
    if (!validNames(headers))
        return streamError(stream, Http2::ProtocolError, QString("Malformed header field"));

    QPointer<Http2Connection> guard(this);
    QPointer<Http2Stream> s(stream);
    callBack(stream->headersReceived, headers, endStream);
    if (!guard)
        return false;
    if (m_closed)
        return false;
    if (endStream && s)
        remoteEnd(s);
    return true;
}

bool Http2Connection::handleData(quint8 flags, quint32 streamId, const QByteArray &frame) {
    if (streamId == 0)
        return connectionError(Http2::ProtocolError, QString("DATA on stream 0"));
    const qint64 length = frame.size();
    if (length > m_recvWindow)
        return connectionError(Http2::FlowControlError, QString("The peer overran the connection window"));
    m_recvWindow -= length;
    QByteArray payload = frame;
    if (!stripPadding(flags, &payload))
        return connectionError(Http2::ProtocolError, QString("Invalid padding"));
    Http2Stream *stream = m_streams.value(streamId);
    if (!stream || (stream->m_state != State::Open && stream->m_state != State::HalfClosedLocal)) {
        consumed(nullptr, length);
        const bool ours = (streamId % 2) == (m_role == Role::Client ? 1U : 0U);
        const quint32 last = ours ? m_nextStreamId : m_lastPeerStreamId + 1;
        if (streamId >= last)
            return connectionError(Http2::ProtocolError, QString("DATA on an idle stream"));
        if (stream)
            return streamError(stream, Http2::StreamClosed, QString("DATA on a closed stream"));
        writeRst(streamId, Http2::StreamClosed);
        return true;
    }
    if (length > stream->m_recvWindow)
        return streamError(stream, Http2::FlowControlError, QString("The peer overran the stream window"));
    stream->m_recvWindow -= length;
    const bool endStream = flags & Http2::EndStreamFlag;
    QPointer<Http2Connection> guard(this);
    QPointer<Http2Stream> s(stream);
    callBack(stream->dataReceived, payload, endStream);
    if (!guard)
        return false;
    if (m_closed)
        return false;
    consumed(s, length);
    if (endStream && s)
        remoteEnd(s);
    return true;
}

void Http2Connection::consumed(Http2Stream *stream, qint64 bytes) {
    if (m_closed || bytes <= 0)
        return;
    const qint64 sessionTarget = std::max<qint64>(kDefaultWindow, qint64(m_config.sessionReceiveWindowSize()));
    m_recvConsumed += bytes;
    if (m_recvConsumed >= sessionTarget / 2 || m_recvWindow < sessionTarget / 2) {
        writeWindowUpdate(0, quint32(m_recvConsumed));
        m_recvWindow += m_recvConsumed;
        m_recvConsumed = 0;
    }
    if (!stream || stream->m_state == State::HalfClosedRemote || stream->m_state == State::Closed)
        return;
    const qint64 streamTarget = std::max<qint64>(kDefaultWindow, qint64(m_config.streamReceiveWindowSize()));
    stream->m_recvConsumed += bytes;
    if (stream->m_recvConsumed >= streamTarget / 2 || stream->m_recvWindow < streamTarget / 2) {
        writeWindowUpdate(stream->m_id, quint32(stream->m_recvConsumed));
        stream->m_recvWindow += stream->m_recvConsumed;
        stream->m_recvConsumed = 0;
    }
}

bool Http2Connection::handleSettings(quint8 flags, quint32 streamId, const QByteArray &payload) {
    if (streamId != 0)
        return connectionError(Http2::ProtocolError, QString("SETTINGS on a stream"));
    if (flags & Http2::AckFlag) {
        if (!payload.isEmpty())
            return connectionError(Http2::FrameSizeError, QString("SETTINGS acknowledgement with a payload"));
        return true;
    }
    if (payload.size() % 6 != 0)
        return connectionError(Http2::FrameSizeError, QString("Invalid SETTINGS frame"));
    m_settingsSeen = true;
    for (qsizetype i = 0; i < payload.size(); i += 6) {
        const quint16 id = quint16((quint8(payload[i]) << 8) | quint8(payload[i + 1]));
        const quint32 value = read32(payload.constData() + i + 2);
        switch (id) {
        case Http2::EnablePush:
            if (value > 1 || (m_role == Role::Client && value != 0))
                return connectionError(Http2::ProtocolError, QString("Invalid SETTINGS_ENABLE_PUSH"));
            break;
        case Http2::MaxConcurrentStreams:
            m_peerMaxStreams = value;
            break;
        case Http2::InitialWindowSize: {
            if (qint64(value) > kMaxWindow)
                return connectionError(Http2::FlowControlError, QString("Invalid SETTINGS_INITIAL_WINDOW_SIZE"));
            const qint64 delta = qint64(value) - m_peerInitialWindow;
            m_peerInitialWindow = value;
            for (Http2Stream *s : std::as_const(m_streams)) {
                s->m_sendWindow += delta;
                if (s->m_sendWindow > kMaxWindow)
                    return connectionError(Http2::FlowControlError, QString("Stream window overflow"));
            }
            break;
        }
        case Http2::MaxFrameSize:
            if (value < 16384 || value > 16777215)
                return connectionError(Http2::ProtocolError, QString("Invalid SETTINGS_MAX_FRAME_SIZE"));
            m_peerMaxFrame = value;
            break;
        default: // HEADER_TABLE_SIZE needs nothing (the encoder adds nothing to the table); others are advisory
            break;
        }
    }
    writeFrame(Http2::SettingsFrame, Http2::AckFlag, 0);
    activateWaiting();
    flush();
    return !m_closed;
}

bool Http2Connection::handleWindowUpdate(quint32 streamId, const QByteArray &payload) {
    if (payload.size() != 4)
        return connectionError(Http2::FrameSizeError, QString("Invalid WINDOW_UPDATE frame"));
    const qint64 increment = qint64(read32(payload.constData()) & 0x7fffffffU);
    if (streamId == 0) {
        if (increment == 0)
            return connectionError(Http2::ProtocolError, QString("WINDOW_UPDATE of 0"));
        m_sendWindow += increment;
        if (m_sendWindow > kMaxWindow)
            return connectionError(Http2::FlowControlError, QString("Connection window overflow"));
        flush();
        return !m_closed;
    }
    Http2Stream *stream = m_streams.value(streamId);
    if (!stream)
        return true; // closed streams may still get updates
    if (increment == 0)
        return streamError(stream, Http2::ProtocolError, QString("WINDOW_UPDATE of 0"));
    stream->m_sendWindow += increment;
    if (stream->m_sendWindow > kMaxWindow)
        return streamError(stream, Http2::FlowControlError, QString("Stream window overflow"));
    flushStream(stream);
    return !m_closed;
}

bool Http2Connection::handleRstStream(quint32 streamId, const QByteArray &payload) {
    if (streamId == 0)
        return connectionError(Http2::ProtocolError, QString("RST_STREAM on stream 0"));
    if (payload.size() != 4)
        return connectionError(Http2::FrameSizeError, QString("Invalid RST_STREAM frame"));
    Http2Stream *stream = m_streams.value(streamId);
    if (!stream) {
        const bool ours = (streamId % 2) == (m_role == Role::Client ? 1U : 0U);
        if (streamId >= (ours ? m_nextStreamId : m_lastPeerStreamId + 1))
            return connectionError(Http2::ProtocolError, QString("RST_STREAM on an idle stream"));
        return true;
    }
    const quint32 code = read32(payload.constData());
    stream->m_state = State::Closed;
    QPointer<Http2Connection> guard(this);
    QPointer<Http2Stream> s(stream);
    closeStream(stream);
    if (s)
        callBack(s->errorOccurred, code, QString("Stream reset by the peer: ") + Http2::errorName(code));
    return guard && !m_closed;
}

bool Http2Connection::handleGoAway(quint32 streamId, const QByteArray &payload) {
    if (streamId != 0)
        return connectionError(Http2::ProtocolError, QString("GOAWAY on a stream"));
    if (payload.size() < 8)
        return connectionError(Http2::FrameSizeError, QString("Invalid GOAWAY frame"));
    const quint32 last = read32(payload.constData()) & 0x7fffffffU;
    const quint32 code = read32(payload.constData() + 4);
    m_goAwayReceived = true;
    QPointer<Http2Connection> guard(this);
    // Our streams above `last` were not processed; those waiting to open never will be.
    QList<QPointer<Http2Stream>> refused;
    for (Http2Stream *s : std::as_const(m_streams)) {
        const bool ours = (s->m_id % 2) == (m_role == Role::Client ? 1U : 0U);
        if (ours && s->m_id > last)
            refused.append(s);
    }
    for (const auto &s : std::as_const(m_waiting))
        refused.append(s);
    m_waiting.clear();
    for (const QPointer<Http2Stream> &s : std::as_const(refused)) {
        if (!s)
            continue;
        s->m_waitingToOpen = false;
        s->m_state = State::Closed;
        closeStream(s);
        if (s)
            callBack(s->errorOccurred, quint32(Http2::RefusedStream),
                     QString("The server is shutting down the connection"));
        if (!guard)
            return false;
    }
    if (guard)
        callBack(goAwayReceived, code);
    return guard && !m_closed;
}

void Http2Connection::writeFrame(quint8 type, quint8 flags, quint32 streamId, const QByteArray &payload) {
    if (!m_device)
        return;
    QByteArray frame;
    frame.reserve(9 + payload.size());
    const quint32 length = quint32(payload.size());
    frame.append(char(quint8(length >> 16)));
    frame.append(char(quint8(length >> 8)));
    frame.append(char(quint8(length)));
    frame.append(char(type));
    frame.append(char(flags));
    append32(&frame, streamId & 0x7fffffffU);
    frame.append(payload);
    m_device->write(frame);
}

void Http2Connection::writeHeaderBlock(quint32 streamId, const Hpack::HeaderList &headers, bool endStream) {
    QByteArray block;
    m_encoder.encode(headers, &block);
    const qsizetype max = qsizetype(m_peerMaxFrame);
    qsizetype pos = 0;
    bool first = true;
    do {
        const qsizetype n = std::min(max, block.size() - pos);
        const bool last = pos + n >= block.size();
        quint8 flags = last ? Http2::EndHeadersFlag : 0;
        if (first && endStream)
            flags |= Http2::EndStreamFlag;
        writeFrame(first ? Http2::HeadersFrame : Http2::ContinuationFrame, flags, streamId, block.mid(pos, n));
        pos += n;
        first = false;
    } while (pos < block.size());
}

void Http2Connection::writeRst(quint32 streamId, quint32 errorCode) {
    QByteArray payload;
    append32(&payload, errorCode);
    writeFrame(Http2::RstStreamFrame, 0, streamId, payload);
}

void Http2Connection::writeWindowUpdate(quint32 streamId, quint32 increment) {
    if (increment == 0)
        return;
    QByteArray payload;
    append32(&payload, increment & 0x7fffffffU);
    writeFrame(Http2::WindowUpdateFrame, 0, streamId, payload);
}

bool Http2Connection::connectionError(quint32 code, const QString &text) {
    if (m_closed)
        return false;
    QByteArray payload;
    append32(&payload, m_lastPeerStreamId);
    append32(&payload, code);
    payload.append(text.toUtf8());
    writeFrame(Http2::GoAwayFrame, 0, 0, payload);
    m_goAwaySent = true;
    m_closed = true;
    QPointer<Http2Connection> guard(this);
    const QString message = QString("HTTP/2 ") + Http2::errorName(code) + QString(": ") + text;
    failAll(code, message);
    if (guard)
        callBack(connectionClosed, code, message);
    return false;
}

bool Http2Connection::streamError(Http2Stream *stream, quint32 code, const QString &text) {
    QPointer<Http2Connection> guard(this);
    QPointer<Http2Stream> s(stream);
    if (stream->m_state != State::Closed) {
        writeRst(stream->m_id, code);
        stream->m_state = State::Closed;
        closeStream(stream);
    }
    if (s)
        callBack(s->errorOccurred, code, QString("HTTP/2 ") + Http2::errorName(code) + QString(": ") + text);
    return guard && !m_closed;
}

void Http2Connection::failAll(quint32 code, const QString &text) {
    QList<QPointer<Http2Stream>> all;
    for (Http2Stream *s : std::as_const(m_streams))
        all.append(s);
    for (const auto &s : std::as_const(m_waiting))
        all.append(s);
    m_waiting.clear();
    QPointer<Http2Connection> guard(this);
    for (const QPointer<Http2Stream> &s : std::as_const(all)) {
        if (!s || !guard)
            continue;
        s->m_waitingToOpen = false;
        s->m_state = State::Closed;
        closeStream(s);
        if (s)
            callBack(s->errorOccurred, code, text);
    }
}

bool Http2Connection::openStream(Http2Stream *stream, const Hpack::HeaderList &headers, bool endStream, bool queued) {
    if (isGoingAway())
        return false;
    if (!m_started || quint32(m_active) >= m_peerMaxStreams || (!queued && !m_waiting.isEmpty())) {
        stream->m_waitingToOpen = true;
        stream->m_openHeaders = headers;
        stream->m_openEnd = endStream;
        stream->m_outEnd = endStream;
        m_waiting.append(stream);
        return true;
    }
    if (m_nextStreamId > 0x7fffffffU)
        return false;
    stream->m_id = m_nextStreamId;
    m_nextStreamId += 2;
    stream->m_state = State::Open;
    stream->m_sendWindow = m_peerInitialWindow;
    stream->m_recvWindow = std::max<qint64>(kDefaultWindow, qint64(m_config.streamReceiveWindowSize()));
    m_streams.insert(stream->m_id, stream);
    ++m_active;
    // END_STREAM goes with the headers only if nothing else is queued.
    const bool endNow = endStream && stream->m_outData.isEmpty() && !stream->m_hasTrailers;
    writeHeaderBlock(stream->m_id, headers, endNow);
    if (endNow)
        localEnd(stream);
    else
        flushStream(stream);
    return true;
}

void Http2Connection::activateWaiting() {
    while (!m_waiting.isEmpty() && quint32(m_active) < m_peerMaxStreams && !isGoingAway()) {
        QPointer<Http2Stream> s = m_waiting.takeFirst();
        if (!s)
            continue;
        s->m_waitingToOpen = false;
        const Hpack::HeaderList headers = std::move(s->m_openHeaders);
        s->m_openHeaders.clear();
        openStream(s, headers, s->m_openEnd, true);
    }
}

void Http2Connection::flush() {
    const QList<Http2Stream *> streams = m_streams.values();
    QList<QPointer<Http2Stream>> guarded;
    for (Http2Stream *s : streams)
        guarded.append(s);
    for (const QPointer<Http2Stream> &s : std::as_const(guarded)) {
        if (m_closed || m_sendWindow <= 0)
            return;
        if (s)
            flushStream(s);
    }
}

void Http2Connection::flushStream(Http2Stream *stream) {
    if (m_closed || stream->m_waitingToOpen)
        return;
    if (stream->m_state != State::Open && stream->m_state != State::HalfClosedRemote)
        return;
    QPointer<Http2Stream> s(stream);
    qint64 written = 0;
    while (!stream->m_outData.isEmpty()) {
        const qint64 n =
            std::min({qint64(stream->m_outData.size()), m_sendWindow, stream->m_sendWindow, qint64(m_peerMaxFrame)});
        if (n <= 0)
            break;
        const bool last = n == stream->m_outData.size();
        const bool end = last && stream->m_outEnd && !stream->m_hasTrailers;
        writeFrame(Http2::DataFrame, end ? Http2::EndStreamFlag : 0, stream->m_id,
                   stream->m_outData.left(qsizetype(n)));
        stream->m_outData.remove(0, qsizetype(n));
        m_sendWindow -= n;
        stream->m_sendWindow -= n;
        written += n;
        if (end) {
            localEnd(stream);
            break;
        }
    }
    if (written > 0 && s)
        callBack(s->dataWritten, written);
    if (!s || m_closed || !s->m_outData.isEmpty())
        return;
    if (s->m_state != State::Open && s->m_state != State::HalfClosedRemote)
        return;
    if (s->m_hasTrailers) {
        s->m_hasTrailers = false;
        const Hpack::HeaderList trailers = std::move(s->m_trailers);
        s->m_trailers.clear();
        writeHeaderBlock(s->m_id, trailers, true);
        localEnd(s);
    } else if (s->m_outEnd && written == 0) {
        writeFrame(Http2::DataFrame, Http2::EndStreamFlag, s->m_id); // an empty DATA frame ends the stream
        localEnd(s);
    }
}

void Http2Connection::localEnd(Http2Stream *stream) {
    stream->m_outEnd = false;
    if (stream->m_state == State::Open) {
        stream->m_state = State::HalfClosedLocal;
    } else if (stream->m_state == State::HalfClosedRemote) {
        stream->m_state = State::Closed;
        closeStream(stream);
    }
}

void Http2Connection::remoteEnd(Http2Stream *stream) {
    if (stream->m_state == State::Open) {
        stream->m_state = State::HalfClosedRemote;
        flushStream(stream); // something may be waiting for this, such as trailers
    } else if (stream->m_state == State::HalfClosedLocal) {
        stream->m_state = State::Closed;
        closeStream(stream);
    }
}

void Http2Connection::closeStream(Http2Stream *stream) {
    stream->m_outData.clear();
    stream->m_hasTrailers = false;
    m_waiting.removeAll(QPointer<Http2Stream>(stream));
    if (stream->m_id != 0 && m_streams.value(stream->m_id) == stream) {
        m_streams.remove(stream->m_id);
        --m_active;
    }
    stream->deleteLater();
    if (!m_closed)
        activateWaiting();
}

void Http2Connection::forget(Http2Stream *stream) {
    m_all.removeAll(stream);
    if (stream->m_id != 0 && m_streams.value(stream->m_id) == stream) {
        m_streams.remove(stream->m_id);
        --m_active;
        if (!m_closed && stream->m_state != State::Closed)
            writeRst(stream->m_id, Http2::Cancel);
    }
    for (qsizetype i = m_waiting.size() - 1; i >= 0; --i) {
        if (m_waiting.at(i).data() == stream || !m_waiting.at(i))
            m_waiting.removeAt(i);
    }
}

} // namespace QtPrivate
