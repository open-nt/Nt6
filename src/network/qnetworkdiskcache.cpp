// MIT License - see LICENSE
#include <QtCore/qbuffer.h>
#include <QtCore/qcryptographichash.h>
#include <QtCore/qdatastream.h>
#include <QtCore/qdir.h>
#include <QtCore/qdiriterator.h>
#include <QtCore/qfile.h>
#include <QtCore/qfileinfo.h>
#include <QtCore/qsavefile.h>
#include <QtNetwork/qnetworkdiskcache.h>

#include <algorithm>

namespace {

constexpr quint32 kMagic = 0x4E74430A; // "NtC\n"
constexpr qint32 kFormat = 1;
// The subdirectory of the cache directory that holds the entries, so that clear() never touches other files.
const char *const kDataDirectory = "nt-network-cache-1";

struct Entry {
    QString path;
    qint64 size;
    QDateTime time;
};

QList<Entry> listEntries(const QString &root) {
    QList<Entry> entries;
    if (root.isEmpty())
        return entries;
    QDirIterator it(root, QStringList{QStringLiteral("*.d")}, QDir::Files, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QFileInfo info(it.next());
        entries.append({info.filePath(), info.size(), info.lastModified()});
    }
    return entries;
}

} // namespace

/*!
    \class QNetworkDiskCache
    \brief The QNetworkDiskCache class stores HTTP responses in a directory.

    Set a directory and give the cache to a QNetworkAccessManager:

    \code
    auto *cache = new QNetworkDiskCache;
    cache->setCacheDirectory(QStandardPaths::writableLocation(QStandardPaths::CacheLocation));
    manager.setCache(cache);
    \endcode

    Each response is one file in a subdirectory of the cache directory, named after a hash of its URL. When the files
    grow past maximumCacheSize(), expire() removes the oldest until they take up less than 90% of it.

    \differences
    The file format is Nt's own: a cache directory written by Qt is not read, and the other way round. A response
    is kept in memory until it is complete, and then written in one go. The age of an entry is the time its file
    was written, not the time it was last read.
    \enddifferences

    \sa QAbstractNetworkCache, QNetworkAccessManager::setCache()
*/

/*!
    Constructs a disk cache with the given \a parent. It stores nothing until setCacheDirectory() is called.
*/
QNetworkDiskCache::QNetworkDiskCache(QObject *parent) : QAbstractNetworkCache(parent) {}

/*!
    Destroys the cache object. The files stay in the directory, and responses that were being stored are dropped.
*/
QNetworkDiskCache::~QNetworkDiskCache() { qDeleteAll(m_pending.keys()); }

/*!
    Returns the directory of the cache.

    \sa setCacheDirectory()
*/
QString QNetworkDiskCache::cacheDirectory() const { return m_directory; }

/*!
    Sets the directory of the cache to \a cacheDir, creating it if needed, and works out how much it holds.
*/
void QNetworkDiskCache::setCacheDirectory(const QString &cacheDir) {
    if (cacheDir.isEmpty()) {
        m_directory.clear();
        m_size = 0;
        return;
    }
    m_directory = QDir(cacheDir).absolutePath();
    QDir().mkpath(m_directory + QChar(u'/') + QLatin1String(kDataDirectory));
    m_size = expire();
}

/*!
    Returns the size, in bytes, that the cache keeps itself under. The default is 50 MB.

    \sa setMaximumCacheSize()
*/
qint64 QNetworkDiskCache::maximumCacheSize() const { return m_maximum; }

/*!
    Sets the size, in bytes, that the cache keeps itself under to \a size, and removes old entries if it is over.
*/
void QNetworkDiskCache::setMaximumCacheSize(qint64 size) {
    m_maximum = qMax<qint64>(0, size);
    if (!m_directory.isEmpty())
        m_size = expire();
}

/*!
    \reimp
*/
qint64 QNetworkDiskCache::cacheSize() const { return m_size; }

QString QNetworkDiskCache::fileNameFor(const QUrl &url) const {
    if (m_directory.isEmpty())
        return QString();
    const QByteArray key = url.adjusted(QUrl::RemoveFragment).toEncoded();
    const QString hash = QString::fromLatin1(QCryptographicHash::hash(key, QCryptographicHash::Sha1).toHex());
    return m_directory + QChar(u'/') + QLatin1String(kDataDirectory) + QChar(u'/') + hash.left(2) + QChar(u'/') + hash +
           QStringLiteral(".d");
}

bool QNetworkDiskCache::writeEntry(const QString &fileName, const QNetworkCacheMetaData &metaData,
                                   const QByteArray &body) {
    if (fileName.isEmpty())
        return false;
    QDir().mkpath(QFileInfo(fileName).absolutePath());
    const qint64 before = QFileInfo(fileName).exists() ? QFileInfo(fileName).size() : 0;
    QSaveFile file(fileName);
    if (!file.open(QIODevice::WriteOnly))
        return false;
    QDataStream out(&file);
    out.setVersion(QDataStream::Qt_6_0);
    out << kMagic << kFormat << metaData << body;
    if (out.status() != QDataStream::Ok || !file.commit())
        return false;
    m_size += QFileInfo(fileName).size() - before;
    return true;
}

bool QNetworkDiskCache::readEntry(const QString &fileName, QNetworkCacheMetaData *metaData, QByteArray *body) const {
    if (fileName.isEmpty())
        return false;
    QFile file(fileName);
    if (!file.open(QIODevice::ReadOnly))
        return false;
    QDataStream in(&file);
    in.setVersion(QDataStream::Qt_6_0);
    quint32 magic = 0;
    qint32 format = 0;
    in >> magic >> format;
    if (magic != kMagic || format != kFormat)
        return false;
    QNetworkCacheMetaData meta;
    in >> meta;
    if (body)
        in >> *body;
    if (in.status() != QDataStream::Ok || !meta.isValid())
        return false;
    *metaData = meta;
    return true;
}

/*!
    \reimp
*/
QNetworkCacheMetaData QNetworkDiskCache::metaData(const QUrl &url) {
    QNetworkCacheMetaData meta;
    if (!readEntry(fileNameFor(url), &meta, nullptr) || meta.url() != url.adjusted(QUrl::RemoveFragment))
        return QNetworkCacheMetaData();
    return meta;
}

/*!
    Returns the metadata stored in the cache file \a fileName, or invalid metadata if it is not one.
*/
QNetworkCacheMetaData QNetworkDiskCache::fileMetaData(const QString &fileName) const {
    QNetworkCacheMetaData meta;
    if (!readEntry(fileName, &meta, nullptr))
        return QNetworkCacheMetaData();
    return meta;
}

/*!
    \reimp
*/
void QNetworkDiskCache::updateMetaData(const QNetworkCacheMetaData &metaData) {
    const QString fileName = fileNameFor(metaData.url());
    QNetworkCacheMetaData old;
    QByteArray body;
    if (!readEntry(fileName, &old, &body) || old.url() != metaData.url())
        return;
    if (!metaData.saveToDisk()) {
        remove(metaData.url());
        return;
    }
    writeEntry(fileName, metaData, body);
}

/*!
    \reimp
*/
QIODevice *QNetworkDiskCache::data(const QUrl &url) {
    QNetworkCacheMetaData meta;
    QByteArray body;
    if (!readEntry(fileNameFor(url), &meta, &body) || meta.url() != url.adjusted(QUrl::RemoveFragment))
        return nullptr;
    auto *buffer = new QBuffer;
    buffer->setData(body);
    buffer->open(QIODevice::ReadOnly);
    return buffer;
}

/*!
    \reimp
*/
bool QNetworkDiskCache::remove(const QUrl &url) {
    const QUrl key = url.adjusted(QUrl::RemoveFragment);
    for (auto it = m_pending.begin(); it != m_pending.end();) {
        if (it.value().url() == key) {
            delete it.key();
            it = m_pending.erase(it);
        } else {
            ++it;
        }
    }
    const QString fileName = fileNameFor(url);
    if (fileName.isEmpty() || !QFileInfo::exists(fileName))
        return false;
    const qint64 size = QFileInfo(fileName).size();
    if (!QFile::remove(fileName))
        return false;
    m_size = qMax<qint64>(0, m_size - size);
    return true;
}

/*!
    \reimp
    Returns \c nullptr if no directory is set, if \a metaData may not be saved to disk, or if its
    \c Content-Length is larger than the cache.
*/
QIODevice *QNetworkDiskCache::prepare(const QNetworkCacheMetaData &metaData) {
    if (m_directory.isEmpty() || !metaData.isValid() || !metaData.saveToDisk())
        return nullptr;
    for (const auto &h : metaData.rawHeaders()) {
        if (h.first.toLower() == "content-length") {
            bool ok = false;
            const qint64 length = h.second.trimmed().toLongLong(&ok);
            if (ok && length > m_maximum)
                return nullptr;
        }
    }
    auto *buffer = new QBuffer(this);
    buffer->open(QIODevice::WriteOnly);
    m_pending.insert(buffer, metaData);
    return buffer;
}

/*!
    \reimp
*/
void QNetworkDiskCache::insert(QIODevice *device) {
    auto *buffer = static_cast<QBuffer *>(device);
    if (!m_pending.contains(buffer))
        return;
    // Taken out by value: the entry is gone once the buffer leaves the table.
    const QNetworkCacheMetaData meta = m_pending.take(buffer);
    const QByteArray body = buffer->data();
    delete buffer;
    if (body.size() > m_maximum)
        return;
    writeEntry(fileNameFor(meta.url()), meta, body);
    if (m_size > m_maximum)
        m_size = expire();
}

/*!
    \reimp
    Removes every entry of the cache. Other files in the cache directory are left alone.
*/
void QNetworkDiskCache::clear() {
    qDeleteAll(m_pending.keys());
    m_pending.clear();
    if (!m_directory.isEmpty()) {
        QDir data(m_directory + QChar(u'/') + QLatin1String(kDataDirectory));
        data.removeRecursively();
        QDir().mkpath(data.absolutePath());
    }
    m_size = 0;
}

/*!
    Removes the oldest entries until the cache takes up less than 90% of maximumCacheSize(), if it is over it, and
    returns the size of the cache afterwards. It is called when an entry is inserted and the cache is too large.
    Reimplement it to choose other entries.
*/
qint64 QNetworkDiskCache::expire() {
    if (m_directory.isEmpty())
        return 0;
    QList<Entry> entries = listEntries(m_directory + QChar(u'/') + QLatin1String(kDataDirectory));
    qint64 total = 0;
    for (const Entry &e : std::as_const(entries))
        total += e.size;
    if (total <= m_maximum)
        return total;
    std::stable_sort(entries.begin(), entries.end(), [](const Entry &a, const Entry &b) { return a.time < b.time; });
    const qint64 goal = m_maximum / 10 * 9;
    for (const Entry &e : std::as_const(entries)) {
        if (total <= goal)
            break;
        if (QFile::remove(e.path))
            total -= e.size;
    }
    return total;
}

#include "moc_qnetworkdiskcache.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
