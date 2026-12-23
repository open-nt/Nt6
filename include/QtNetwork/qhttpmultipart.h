// MIT License - see LICENSE
#pragma once

#include <QtCore/qbytearray.h>
#include <QtCore/qlist.h>
#include <QtCore/qobject.h>
#include <QtCore/qpointer.h>
#include <QtCore/qvariant.h>
#include <QtNetwork/qnetworkrequest.h>

#include <utility>

class QIODevice;

class QHttpPart {
public:
    QHttpPart();

    void setHeader(QNetworkRequest::KnownHeaders header, const QVariant &value);
    void setRawHeader(const QByteArray &headerName, const QByteArray &headerValue);
    void setBody(const QByteArray &body);
    void setBodyDevice(QIODevice *device);

    void swap(QHttpPart &other) noexcept;
    bool operator==(const QHttpPart &other) const;
    /*!
        Returns \c true if this part differs from \a other.
    */
    bool operator!=(const QHttpPart &other) const { return !(*this == other); }

private:
    friend class QHttpMultiPart;
    QList<std::pair<QByteArray, QByteArray>> m_headers;
    QByteArray m_body;
    QPointer<QIODevice> m_device;
};

class QHttpMultiPart : public QObject {
    Q_OBJECT
public:
    enum ContentType { MixedType, RelatedType, FormDataType, AlternativeType };
    Q_ENUM(ContentType)

    explicit QHttpMultiPart(QObject *parent = nullptr);
    explicit QHttpMultiPart(ContentType contentType, QObject *parent = nullptr);
    ~QHttpMultiPart() override;

    void append(const QHttpPart &httpPart);
    void setContentType(ContentType contentType);
    QByteArray boundary() const;
    void setBoundary(const QByteArray &boundary);

private:
    friend class QNetworkAccessManager;
    QByteArray contentTypeHeader() const;
    QByteArray serialize(bool *ok) const;

    ContentType m_type = MixedType;
    QByteArray m_boundary;
    QList<QHttpPart> m_parts;
};
