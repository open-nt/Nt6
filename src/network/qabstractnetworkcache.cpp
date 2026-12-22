// MIT License - see LICENSE
#include <QtCore/qdatastream.h>
#include <QtNetwork/qabstractnetworkcache.h>

#include <utility>

/*!
    \class QNetworkCacheMetaData
    \brief The QNetworkCacheMetaData class describes a response that a network cache stores.

    QNetworkAccessManager fills it in for each response that it puts in its QAbstractNetworkCache: the URL, the
    response headers, the status, the date it was last modified and the date until which it is fresh.

    \differences
    The class is not implicitly shared.
    \enddifferences

    \sa QAbstractNetworkCache, QNetworkDiskCache
*/

/*!
    \typedef QNetworkCacheMetaData::RawHeader

    One header: its name and its value.
*/

/*!
    \typedef QNetworkCacheMetaData::RawHeaderList

    A list of headers in the order of the response.
*/

/*!
    \typedef QNetworkCacheMetaData::AttributesMap

    The attributes of the response, such as QNetworkRequest::HttpStatusCodeAttribute, by attribute.
*/

/*!
    Constructs invalid metadata, which has no URL.
*/
QNetworkCacheMetaData::QNetworkCacheMetaData() = default;

/*!
    Returns \c true if the metadata has a valid URL.
*/
bool QNetworkCacheMetaData::isValid() const { return m_url.isValid() && !m_url.isEmpty(); }

/*!
    Returns the URL of the response.

    \sa setUrl()
*/
QUrl QNetworkCacheMetaData::url() const { return m_url; }

/*!
    Sets the URL of the response to \a url. Its fragment is dropped, since it is never sent.
*/
void QNetworkCacheMetaData::setUrl(const QUrl &url) { m_url = url.adjusted(QUrl::RemoveFragment); }

/*!
    Returns the headers of the response.

    \sa setRawHeaders()
*/
QNetworkCacheMetaData::RawHeaderList QNetworkCacheMetaData::rawHeaders() const { return m_headers; }

/*!
    Sets the headers of the response to \a headers.
*/
void QNetworkCacheMetaData::setRawHeaders(const RawHeaderList &headers) { m_headers = headers; }

/*!
    Returns the date when the resource was last modified, from its \c Last-Modified header.

    \sa setLastModified()
*/
QDateTime QNetworkCacheMetaData::lastModified() const { return m_lastModified; }

/*!
    Sets the date when the resource was last modified to \a dateTime.
*/
void QNetworkCacheMetaData::setLastModified(const QDateTime &dateTime) { m_lastModified = dateTime; }

/*!
    Returns the date until which the stored response may be used without asking the server again. An invalid date
    means that it must always be checked with the server first.

    \sa setExpirationDate()
*/
QDateTime QNetworkCacheMetaData::expirationDate() const { return m_expires; }

/*!
    Sets the date until which the stored response is fresh to \a dateTime.
*/
void QNetworkCacheMetaData::setExpirationDate(const QDateTime &dateTime) { m_expires = dateTime; }

/*!
    Returns \c true if the response may be stored on disk. It is \c false for a response marked \c no-store.

    \sa setSaveToDisk()
*/
bool QNetworkCacheMetaData::saveToDisk() const { return m_saveToDisk; }

/*!
    Sets whether the response may be stored on disk to \a allow.
*/
void QNetworkCacheMetaData::setSaveToDisk(bool allow) { m_saveToDisk = allow; }

/*!
    Returns the attributes of the response.

    \sa setAttributes()
*/
QNetworkCacheMetaData::AttributesMap QNetworkCacheMetaData::attributes() const { return m_attributes; }

/*!
    Sets the attributes of the response to \a attributes.
*/
void QNetworkCacheMetaData::setAttributes(const AttributesMap &attributes) { m_attributes = attributes; }

/*!
    Swaps this metadata with \a other.
*/
void QNetworkCacheMetaData::swap(QNetworkCacheMetaData &other) noexcept { std::swap(*this, other); }

/*!
    Returns \c true if this metadata and \a other are equal in every field.
*/
bool QNetworkCacheMetaData::operator==(const QNetworkCacheMetaData &other) const {
    return m_url == other.m_url && m_headers == other.m_headers && m_lastModified == other.m_lastModified &&
           m_expires == other.m_expires && m_saveToDisk == other.m_saveToDisk && m_attributes == other.m_attributes;
}

// Writes `metaData` to `out`.
QDataStream &operator<<(QDataStream &out, const QNetworkCacheMetaData &metaData) {
    out << metaData.url() << metaData.expirationDate() << metaData.lastModified() << metaData.saveToDisk();
    const auto headers = metaData.rawHeaders();
    out << qint32(headers.size());
    for (const auto &h : headers)
        out << h.first << h.second;
    const auto attributes = metaData.attributes();
    out << qint32(attributes.size());
    for (auto it = attributes.cbegin(); it != attributes.cend(); ++it)
        out << qint32(it.key()) << it.value();
    return out;
}

// Reads `metaData` from `in`.
QDataStream &operator>>(QDataStream &in, QNetworkCacheMetaData &metaData) {
    QUrl url;
    QDateTime expires, lastModified;
    bool saveToDisk = true;
    qint32 count = 0;
    in >> url >> expires >> lastModified >> saveToDisk >> count;
    QNetworkCacheMetaData::RawHeaderList headers;
    for (qint32 i = 0; i < count && in.status() == QDataStream::Ok; ++i) {
        QByteArray name, value;
        in >> name >> value;
        headers.append({name, value});
    }
    QNetworkCacheMetaData::AttributesMap attributes;
    in >> count;
    for (qint32 i = 0; i < count && in.status() == QDataStream::Ok; ++i) {
        qint32 key = 0;
        QVariant value;
        in >> key >> value;
        attributes.insert(static_cast<QNetworkRequest::Attribute>(key), value);
    }
    metaData = QNetworkCacheMetaData();
    if (in.status() != QDataStream::Ok)
        return in;
    metaData.setUrl(url);
    metaData.setExpirationDate(expires);
    metaData.setLastModified(lastModified);
    metaData.setSaveToDisk(saveToDisk);
    metaData.setRawHeaders(headers);
    metaData.setAttributes(attributes);
    return in;
}

/*!
    \class QAbstractNetworkCache
    \brief The QAbstractNetworkCache class is the interface of the caches that QNetworkAccessManager uses.

    QNetworkAccessManager::setCache() installs a cache. The manager then stores the responses to \c GET requests
    with prepare() and insert(), answers from it with metaData() and data() when the request's
    QNetworkRequest::CacheLoadControlAttribute allows, and revalidates stale responses with the server, updating
    them with updateMetaData() when the server answers \c{304 Not Modified}.

    QNetworkDiskCache is the implementation that comes with Nt.

    \sa QNetworkDiskCache, QNetworkCacheMetaData
*/

/*!
    Constructs a cache with the given \a parent.
*/
QAbstractNetworkCache::QAbstractNetworkCache(QObject *parent) : QObject(parent) {}

/*!
    Destroys the cache.
*/
QAbstractNetworkCache::~QAbstractNetworkCache() = default;

/*!
    \fn QNetworkCacheMetaData QAbstractNetworkCache::metaData(const QUrl &url)

    Returns the metadata of the response stored for \a url, or invalid metadata if there is none.
*/

/*!
    \fn void QAbstractNetworkCache::updateMetaData(const QNetworkCacheMetaData &metaData)

    Replaces the metadata stored for the URL of \a metaData, keeping the stored body.
*/

/*!
    \fn QIODevice *QAbstractNetworkCache::data(const QUrl &url)

    Returns a device, open for reading, with the body stored for \a url, or \c nullptr if there is none. The caller
    deletes it.
*/

/*!
    \fn bool QAbstractNetworkCache::remove(const QUrl &url)

    Removes what is stored for \a url, and drops a response for it that is being stored. Returns \c true if
    something was removed.
*/

/*!
    \fn qint64 QAbstractNetworkCache::cacheSize() const

    Returns the number of bytes that the cache uses.
*/

/*!
    \fn QIODevice *QAbstractNetworkCache::prepare(const QNetworkCacheMetaData &metaData)

    Returns a device, open for writing, that the body of the response described by \a metaData is written to, or
    \c nullptr if the cache does not store it. The cache owns the device: it is passed to insert() once the body is
    complete, or dropped with remove().
*/

/*!
    \fn void QAbstractNetworkCache::insert(QIODevice *device)

    Stores the response written to \a device, which prepare() returned.
*/

/*!
    \fn void QAbstractNetworkCache::clear()

    Removes everything from the cache.
*/

#include "moc_qabstractnetworkcache.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
