// MIT License - see LICENSE
#pragma once

#include <QtCore/qbytearray.h>
#include <QtCore/qdatetime.h>
#include <QtCore/qhash.h>
#include <QtCore/qlist.h>
#include <QtCore/qobject.h>
#include <QtCore/qurl.h>
#include <QtCore/qvariant.h>
#include <QtNetwork/qnetworkrequest.h>

#include <utility>

class QDataStream;
class QIODevice;

class QNetworkCacheMetaData {
public:
    using RawHeader = std::pair<QByteArray, QByteArray>;
    using RawHeaderList = QList<RawHeader>;
    using AttributesMap = QHash<QNetworkRequest::Attribute, QVariant>;

    QNetworkCacheMetaData();

    bool isValid() const;
    QUrl url() const;
    void setUrl(const QUrl &url);
    RawHeaderList rawHeaders() const;
    void setRawHeaders(const RawHeaderList &headers);
    QDateTime lastModified() const;
    void setLastModified(const QDateTime &dateTime);
    QDateTime expirationDate() const;
    void setExpirationDate(const QDateTime &dateTime);
    bool saveToDisk() const;
    void setSaveToDisk(bool allow);
    AttributesMap attributes() const;
    void setAttributes(const AttributesMap &attributes);

    void swap(QNetworkCacheMetaData &other) noexcept;
    bool operator==(const QNetworkCacheMetaData &other) const;
    /*!
        Returns \c true if this metadata differs from \a other.
    */
    bool operator!=(const QNetworkCacheMetaData &other) const { return !(*this == other); }

private:
    QUrl m_url;
    RawHeaderList m_headers;
    QDateTime m_lastModified;
    QDateTime m_expires;
    bool m_saveToDisk = true;
    AttributesMap m_attributes;
};

QDataStream &operator<<(QDataStream &out, const QNetworkCacheMetaData &metaData);
QDataStream &operator>>(QDataStream &in, QNetworkCacheMetaData &metaData);

class QAbstractNetworkCache : public QObject {
    Q_OBJECT
public:
    ~QAbstractNetworkCache() override;

    virtual QNetworkCacheMetaData metaData(const QUrl &url) = 0;
    virtual void updateMetaData(const QNetworkCacheMetaData &metaData) = 0;
    virtual QIODevice *data(const QUrl &url) = 0;
    virtual bool remove(const QUrl &url) = 0;
    virtual qint64 cacheSize() const = 0;

    virtual QIODevice *prepare(const QNetworkCacheMetaData &metaData) = 0;
    virtual void insert(QIODevice *device) = 0;

public slots:
    virtual void clear() = 0;

protected:
    explicit QAbstractNetworkCache(QObject *parent = nullptr);
};

Q_DECLARE_METATYPE(QNetworkCacheMetaData)
