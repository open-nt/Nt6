// MIT License - see LICENSE

#include <QtNetwork/qhttp2configuration.h>

namespace {
constexpr unsigned kMaxWindow = 2147483647U; // 2^31 - 1, the largest window of HTTP/2
constexpr unsigned kMinFrame = 16384U;
constexpr unsigned kMaxFrame = 16777215U; // 2^24 - 1
} // namespace

/*!
    \class QHttp2Configuration
    \inmodule QtNetwork
    \since 6.4
    \brief The QHttp2Configuration class controls the HTTP/2 parameters of a connection.

    HTTP/2 is used by QNetworkAccessManager for an \c https request when the server chooses it during the TLS
    handshake (ALPN), and for any request with QNetworkRequest::Http2DirectAttribute set; and always by
    QGrpcHttp2Channel. A configuration sets what such a connection announces to the server: the sizes of the windows
    through which the server may send data, the largest frame it may send, and whether header values are compressed
    with the Huffman code of HPACK.

    \code
    QHttp2Configuration h2;
    h2.setStreamReceiveWindowSize(4 * 1024 * 1024);
    QNetworkRequest request(QUrl("https://example.com/big.bin"));
    request.setHttp2Configuration(h2);
    \endcode

    \differences
    Server push is never used: serverPushEnabled() is stored, and the connection always tells the server that it must
    not push. The defaults are those of Nt: a session window of 16 MiB, a stream window of 1 MiB, frames of at most
    16 KiB and 100 concurrent streams. The setters only check the ranges of RFC 9113.
    \enddifferences

    \sa QNetworkRequest::setHttp2Configuration(), QGrpcHttp2Channel
*/

/*!
    \fn QHttp2Configuration::QHttp2Configuration()

    Constructs a configuration with the default parameters.
*/

/*!
    \fn void QHttp2Configuration::swap(QHttp2Configuration &other)

    Swaps this configuration with \a other.
*/

/*!
    \fn bool QHttp2Configuration::operator==(const QHttp2Configuration &a, const QHttp2Configuration &b)

    Returns \c true if \a a and \a b have the same parameters.
*/

/*!
    \fn bool QHttp2Configuration::operator!=(const QHttp2Configuration &a, const QHttp2Configuration &b)

    Returns \c true if \a a and \a b differ in any parameter.
*/

/*!
    Sets whether server push is allowed to \a enable.

    \sa serverPushEnabled()
*/
void QHttp2Configuration::setServerPushEnabled(bool enable) { m_push = enable; }

/*!
    Returns \c true if server push was allowed. Nt never uses server push. The default is \c false.

    \sa setServerPushEnabled()
*/
bool QHttp2Configuration::serverPushEnabled() const { return m_push; }

/*!
    Sets whether header values are compressed with the Huffman code of HPACK to \a enable. A value is sent coded
    only where that makes it shorter.

    \sa huffmanCompressionEnabled()
*/
void QHttp2Configuration::setHuffmanCompressionEnabled(bool enable) { m_huffman = enable; }

/*!
    Returns \c true if header values are compressed with the Huffman code. The default is \c true.

    \sa setHuffmanCompressionEnabled()
*/
bool QHttp2Configuration::huffmanCompressionEnabled() const { return m_huffman; }

/*!
    Sets the window of the whole connection, the number of bytes that the server may send on all streams together
    before the client grants more, to \a size. Returns \c false, and changes nothing, if \a size is 0 or larger than
    2^31 - 1.

    \sa sessionReceiveWindowSize()
*/
bool QHttp2Configuration::setSessionReceiveWindowSize(unsigned size) {
    if (size == 0 || size > kMaxWindow)
        return false;
    m_sessionWindow = size;
    return true;
}

/*!
    Returns the window of the whole connection. The default is 16 MiB.

    \sa setSessionReceiveWindowSize()
*/
unsigned QHttp2Configuration::sessionReceiveWindowSize() const { return m_sessionWindow; }

/*!
    Sets the window of each stream, the number of bytes that the server may send on one stream before the client
    grants more, to \a size. Returns \c false, and changes nothing, if \a size is 0 or larger than 2^31 - 1.

    \sa streamReceiveWindowSize()
*/
bool QHttp2Configuration::setStreamReceiveWindowSize(unsigned size) {
    if (size == 0 || size > kMaxWindow)
        return false;
    m_streamWindow = size;
    return true;
}

/*!
    Returns the window of each stream. The default is 1 MiB.

    \sa setStreamReceiveWindowSize()
*/
unsigned QHttp2Configuration::streamReceiveWindowSize() const { return m_streamWindow; }

/*!
    Sets the largest frame that the server may send to \a size. Returns \c false, and changes nothing, if \a size is
    smaller than 16384 or larger than 2^24 - 1.

    \sa maxFrameSize()
*/
bool QHttp2Configuration::setMaxFrameSize(unsigned size) {
    if (size < kMinFrame || size > kMaxFrame)
        return false;
    m_maxFrameSize = size;
    return true;
}

/*!
    Returns the largest frame that the server may send. The default is 16384.

    \sa setMaxFrameSize()
*/
unsigned QHttp2Configuration::maxFrameSize() const { return m_maxFrameSize; }

/*!
    Sets the number of streams that the peer may open at the same time to \a value.

    \sa maxConcurrentStreams()
*/
void QHttp2Configuration::setMaxConcurrentStreams(unsigned value) { m_maxConcurrentStreams = value; }

/*!
    Returns the number of streams that the peer may open at the same time. The default is 100.

    \sa setMaxConcurrentStreams()
*/
unsigned QHttp2Configuration::maxConcurrentStreams() const { return m_maxConcurrentStreams; }
