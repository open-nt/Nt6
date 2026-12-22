// MIT License - see LICENSE
#include <QtCore/qiodevice.h>
#include <QtCore/qrandom.h>
#include <QtNetwork/qhttpmultipart.h>

#include "qnetworkheaders_p.h"

namespace {

QByteArray randomBoundary() {
    QByteArray bytes;
    for (int i = 0; i < 4; ++i) {
        const quint32 r = QRandomGenerator::global()->generate();
        bytes.append(reinterpret_cast<const char *>(&r), sizeof(r));
    }
    return "nt-boundary-" + bytes.toHex();
}

// Characters that a boundary may hold without quotes (RFC 2046, "bchars" minus the space).
bool isPlainBoundary(const QByteArray &boundary) {
    for (char c : boundary) {
        const bool alnum = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9');
        if (!alnum && c != '\'' && c != '+' && c != '_' && c != '-' && c != '.')
            return false;
    }
    return !boundary.isEmpty();
}

} // namespace

/*!
    \class QHttpPart
    \brief The QHttpPart class holds one part of a MIME multipart message.

    A part has headers, usually \c Content-Type and \c Content-Disposition, and a body that is either a byte array
    or a device. Append it to a QHttpMultiPart:

    \code
    QHttpPart text;
    text.setHeader(QNetworkRequest::ContentDispositionHeader, "form-data; name=\"comment\"");
    text.setBody("Looks good");
    \endcode

    \differences
    The class is not implicitly shared. There is no \c setHeaders() or \c headers() with QHttpHeaders.
    \enddifferences

    \sa QHttpMultiPart
*/

/*!
    Constructs a part with no headers and an empty body.
*/
QHttpPart::QHttpPart() = default;

/*!
    Sets the known \a header of the part to \a value, written as QNetworkRequest::setHeader() writes it. An invalid
    \a value removes it.
*/
void QHttpPart::setHeader(QNetworkRequest::KnownHeaders header, const QVariant &value) {
    setRawHeader(QtPrivate::networkHeaderName(header), QtPrivate::networkHeaderBytes(header, value));
}

/*!
    Sets the header \a headerName of the part to \a headerValue, replacing any previous value. An empty value
    removes it.
*/
void QHttpPart::setRawHeader(const QByteArray &headerName, const QByteArray &headerValue) {
    for (qsizetype i = 0; i < m_headers.size(); ++i) {
        if (QtPrivate::networkSameHeaderName(m_headers.at(i).first, headerName)) {
            m_headers.removeAt(i);
            break;
        }
    }
    if (!headerValue.isEmpty())
        m_headers.append({headerName, headerValue});
}

/*!
    Sets the body of the part to \a body. A body device set with setBodyDevice() takes precedence.
*/
void QHttpPart::setBody(const QByteArray &body) { m_body = body; }

/*!
    Sets the body of the part to what \a device holds from its current position, for large bodies such as files.
    The device must be open for reading and stay alive until the request has been sent; giving the device the
    QHttpMultiPart as its parent does that.
*/
void QHttpPart::setBodyDevice(QIODevice *device) { m_device = device; }

/*!
    Swaps this part with \a other.
*/
void QHttpPart::swap(QHttpPart &other) noexcept { std::swap(*this, other); }

/*!
    Returns \c true if this part and \a other have the same headers and the same body or body device.
*/
bool QHttpPart::operator==(const QHttpPart &other) const {
    return m_headers == other.m_headers && m_body == other.m_body && m_device == other.m_device;
}

/*!
    \class QHttpMultiPart
    \brief The QHttpMultiPart class is a MIME multipart message for an HTTP request.

    Build the message from QHttpPart objects and send it with QNetworkAccessManager::post() or put(), which sets the
    \c Content-Type of the request with the boundary:

    \code
    auto *multiPart = new QHttpMultiPart(QHttpMultiPart::FormDataType);
    QHttpPart field;
    field.setHeader(QNetworkRequest::ContentDispositionHeader, "form-data; name=\"title\"");
    field.setBody("Holiday");
    QHttpPart image;
    image.setHeader(QNetworkRequest::ContentTypeHeader, "image/jpeg");
    image.setHeader(QNetworkRequest::ContentDispositionHeader, "form-data; name=\"photo\"; filename=\"a.jpg\"");
    auto *file = new QFile("a.jpg", multiPart);
    file->open(QIODevice::ReadOnly);
    image.setBodyDevice(file);
    multiPart->append(field);
    multiPart->append(image);
    QNetworkReply *reply = manager.post(request, multiPart);
    multiPart->setParent(reply); // deleted with the reply
    \endcode

    \differences
    The whole message, devices included, is read into memory when the request is made, so uploads are not
    streamed. The default boundary is Nt's own random string.
    \enddifferences

    \sa QHttpPart, QNetworkAccessManager::post()
*/

/*!
    \enum QHttpMultiPart::ContentType

    The subtype of the multipart message.

    \value MixedType \c multipart/mixed: independent parts.
    \value RelatedType \c multipart/related: parts of one compound object.
    \value FormDataType \c multipart/form-data: the fields of an HTML form.
    \value AlternativeType \c multipart/alternative: the same content in different forms.
*/

/*!
    Constructs a \c multipart/mixed message with the given \a parent.
*/
QHttpMultiPart::QHttpMultiPart(QObject *parent) : QObject(parent), m_boundary(randomBoundary()) {}

/*!
    Constructs a message of the given \a contentType with the given \a parent.
*/
QHttpMultiPart::QHttpMultiPart(ContentType contentType, QObject *parent)
    : QObject(parent), m_type(contentType), m_boundary(randomBoundary()) {}

/*!
    Destroys the message. The devices of its parts are destroyed only if they are its children.
*/
QHttpMultiPart::~QHttpMultiPart() = default;

/*!
    Appends \a httpPart to the message.
*/
void QHttpMultiPart::append(const QHttpPart &httpPart) { m_parts.append(httpPart); }

/*!
    Sets the subtype of the message to \a contentType.
*/
void QHttpMultiPart::setContentType(ContentType contentType) { m_type = contentType; }

/*!
    Returns the boundary that separates the parts.

    \sa setBoundary()
*/
QByteArray QHttpMultiPart::boundary() const { return m_boundary; }

/*!
    Sets the boundary that separates the parts to \a boundary. It must not occur in any part; the default random
    boundary is very unlikely to.
*/
void QHttpMultiPart::setBoundary(const QByteArray &boundary) { m_boundary = boundary; }

QByteArray QHttpMultiPart::contentTypeHeader() const {
    QByteArray type = "multipart/mixed";
    switch (m_type) {
    case MixedType:
        break;
    case RelatedType:
        type = "multipart/related";
        break;
    case FormDataType:
        type = "multipart/form-data";
        break;
    case AlternativeType:
        type = "multipart/alternative";
        break;
    }
    if (isPlainBoundary(m_boundary))
        return type + "; boundary=" + m_boundary;
    return type + "; boundary=\"" + m_boundary + '"';
}

QByteArray QHttpMultiPart::serialize(bool *ok) const {
    *ok = false;
    if (m_boundary.isEmpty() || m_boundary.contains('\r') || m_boundary.contains('\n'))
        return QByteArray();
    QByteArray out;
    for (const QHttpPart &part : m_parts) {
        out += "--" + m_boundary + "\r\n";
        for (const auto &h : part.m_headers) {
            // A line break would end the part's headers early.
            if (h.first.contains('\r') || h.first.contains('\n') || h.first.contains(':') || h.second.contains('\r') ||
                h.second.contains('\n'))
                return QByteArray();
            out += h.first + ": " + h.second + "\r\n";
        }
        out += "\r\n";
        if (part.m_device)
            out += part.m_device->readAll();
        else
            out += part.m_body;
        out += "\r\n";
    }
    out += "--" + m_boundary + "--\r\n";
    *ok = true;
    return out;
}

#include "moc_qhttpmultipart.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
