// MIT License - see LICENSE
#include <QtGui/qpixmapcache.h>

#include <list>
#include <mutex>

namespace {

// The cached pixmaps, the most recently used first. A pixmap costs its size in kilobytes, as in Qt.
struct Cache {
    struct Entry {
        QString name; // empty for a pixmap inserted without a name
        quint64 id;
        QPixmap pixmap;
        qint64 cost;
    };
    std::mutex mutex;
    std::list<Entry> entries;
    qint64 total = 0;
    int limit = 10240;
    quint64 nextId = 0;

    static qint64 costOf(const QPixmap &pixmap) {
        const QImage image = pixmap.toImage();
        return qMax<qint64>(1, static_cast<qint64>(image.sizeInBytes() / 1024));
    }

    std::list<Entry>::iterator byName(const QString &name) {
        for (auto it = entries.begin(); it != entries.end(); ++it)
            if (!it->name.isEmpty() && it->name == name)
                return it;
        return entries.end();
    }

    std::list<Entry>::iterator byId(quint64 id) {
        for (auto it = entries.begin(); it != entries.end(); ++it)
            if (it->id == id)
                return it;
        return entries.end();
    }

    void erase(std::list<Entry>::iterator it) {
        total -= it->cost;
        entries.erase(it);
    }

    // Removes the least recently used pixmaps until the total fits the limit.
    void trim() {
        while (total > limit && !entries.empty())
            erase(std::prev(entries.end()));
    }

    // Adds a pixmap at the front; returns its id, or 0 if it is larger than the whole cache.
    quint64 add(const QString &name, const QPixmap &pixmap) {
        const qint64 cost = costOf(pixmap);
        if (cost > limit)
            return 0;
        const quint64 id = ++nextId;
        entries.push_front(Entry{name, id, pixmap, cost});
        total += cost;
        trim();
        return id;
    }
};

Cache &cache() {
    static auto *instance = new Cache;
    return *instance;
}

} // namespace

/*!
    \class QPixmapCache
    \inmodule NtGui
    \brief The QPixmapCache class keeps pixmaps that are costly to make, for the whole application.

    A widget that paints the same pixmap often, such as a gradient or a rendered icon, makes it once and finds it in
    the cache after that:

    \code
    QPixmap pixmap;
    const QString key = QStringLiteral("gauge-face-%1").arg(size);
    if (!QPixmapCache::find(key, &pixmap)) {
        pixmap = renderFace(size);
        QPixmapCache::insert(key, pixmap);
    }
    painter.drawPixmap(0, 0, pixmap);
    \endcode

    The cache holds up to cacheLimit() kilobytes, 10240 by default. When it is full, inserting a pixmap removes the
    pixmaps that were used least recently. A pixmap inserted without a name is found again through the Key that
    insert() returned.

    \differences
    The cache can be used from any thread: a lock guards it. A pixmap costs the size of its pixels in kilobytes.
    \enddifferences

    \sa QPixmap
*/

/*!
    \class QPixmapCache::Key
    \since 4.6
    \brief The QPixmapCache::Key class names a pixmap that was inserted into the cache without a name.

    \differences
    None.
    \enddifferences
*/

/*!
    \fn QPixmapCache::Key::Key()

    Constructs a key that names no pixmap.
*/

/*!
    \fn QPixmapCache::Key::~Key()

    Destroys the key. The pixmap stays in the cache.
*/

/*!
    Returns \c true if the key names a pixmap that is still in the cache.
*/
bool QPixmapCache::Key::isValid() const noexcept {
    if (m_id == 0)
        return false;
    Cache &c = cache();
    const std::lock_guard<std::mutex> lock(c.mutex);
    return c.byId(m_id) != c.entries.end();
}

/*!
    Returns the most the cache holds, in kilobytes.

    \sa setCacheLimit()
*/
int QPixmapCache::cacheLimit() {
    Cache &c = cache();
    const std::lock_guard<std::mutex> lock(c.mutex);
    return c.limit;
}

/*!
    Sets the most the cache holds to \a n kilobytes, removing the pixmaps used least recently if it holds more.
*/
void QPixmapCache::setCacheLimit(int n) {
    Cache &c = cache();
    const std::lock_guard<std::mutex> lock(c.mutex);
    c.limit = qMax(0, n);
    c.trim();
}

/*!
    Looks up the pixmap inserted under \a key. If it is in the cache, copies it to \a pixmap and returns \c true;
    otherwise returns \c false and leaves \a pixmap as it is.
*/
bool QPixmapCache::find(const QString &key, QPixmap *pixmap) {
    Cache &c = cache();
    const std::lock_guard<std::mutex> lock(c.mutex);
    const auto it = c.byName(key);
    if (it == c.entries.end())
        return false;
    if (pixmap)
        *pixmap = it->pixmap;
    c.entries.splice(c.entries.begin(), c.entries, it);
    return true;
}

/*!
    \overload

    Looks up the pixmap named by \a key; copies it to \a pixmap and returns \c true if it is still in the cache.
*/
bool QPixmapCache::find(const Key &key, QPixmap *pixmap) {
    if (key.m_id == 0)
        return false;
    Cache &c = cache();
    const std::lock_guard<std::mutex> lock(c.mutex);
    const auto it = c.byId(key.m_id);
    if (it == c.entries.end())
        return false;
    if (pixmap)
        *pixmap = it->pixmap;
    c.entries.splice(c.entries.begin(), c.entries, it);
    return true;
}

/*!
    Inserts \a pixmap under \a key, replacing a pixmap inserted under the same key. Returns \c false if the pixmap
    is larger than the whole cache.
*/
bool QPixmapCache::insert(const QString &key, const QPixmap &pixmap) {
    if (key.isEmpty() || pixmap.isNull())
        return false;
    Cache &c = cache();
    const std::lock_guard<std::mutex> lock(c.mutex);
    const auto it = c.byName(key);
    if (it != c.entries.end())
        c.erase(it);
    return c.add(key, pixmap) != 0;
}

/*!
    \overload

    Inserts \a pixmap without a name and returns the key that finds it again, or an invalid key if the pixmap is
    larger than the whole cache.
*/
QPixmapCache::Key QPixmapCache::insert(const QPixmap &pixmap) {
    Key key;
    if (pixmap.isNull())
        return key;
    Cache &c = cache();
    const std::lock_guard<std::mutex> lock(c.mutex);
    key.m_id = c.add(QString(), pixmap);
    return key;
}

/*!
    Replaces the pixmap named by \a key with \a pixmap. Returns \c false if \a key no longer names a pixmap in the
    cache, or \a pixmap is larger than the whole cache.
*/
bool QPixmapCache::replace(const Key &key, const QPixmap &pixmap) {
    if (key.m_id == 0 || pixmap.isNull())
        return false;
    Cache &c = cache();
    const std::lock_guard<std::mutex> lock(c.mutex);
    const auto it = c.byId(key.m_id);
    if (it == c.entries.end())
        return false;
    const qint64 cost = Cache::costOf(pixmap);
    if (cost > c.limit)
        return false;
    c.total += cost - it->cost;
    it->pixmap = pixmap;
    it->cost = cost;
    c.entries.splice(c.entries.begin(), c.entries, it);
    c.trim();
    return true;
}

/*!
    Removes the pixmap inserted under \a key.
*/
void QPixmapCache::remove(const QString &key) {
    Cache &c = cache();
    const std::lock_guard<std::mutex> lock(c.mutex);
    const auto it = c.byName(key);
    if (it != c.entries.end())
        c.erase(it);
}

/*!
    \overload

    Removes the pixmap named by \a key.
*/
void QPixmapCache::remove(const Key &key) {
    if (key.m_id == 0)
        return;
    Cache &c = cache();
    const std::lock_guard<std::mutex> lock(c.mutex);
    const auto it = c.byId(key.m_id);
    if (it != c.entries.end())
        c.erase(it);
}

/*!
    Removes every pixmap from the cache.
*/
void QPixmapCache::clear() {
    Cache &c = cache();
    const std::lock_guard<std::mutex> lock(c.mutex);
    c.entries.clear();
    c.total = 0;
}
