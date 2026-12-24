// MIT License - see LICENSE
#pragma once

#include <QtCore/qstring.h>
#include <QtGui/qpixmap.h>

class QPixmapCache {
public:
    class Key {
    public:
        Key() = default;
        /*! Constructs a copy of \a other. */
        Key(const Key &other) = default;
        /*! Constructs a key that takes the place of \a other. */
        Key(Key &&other) noexcept = default;
        /*! Makes this key a copy of \a other. */
        Key &operator=(const Key &other) = default;
        /*! Makes this key take the place of \a other. */
        Key &operator=(Key &&other) noexcept = default;
        ~Key() = default;

        /*! Returns \c true if this key and \a key were returned by the same insert(). */
        bool operator==(const Key &key) const noexcept { return m_id == key.m_id; }
        /*! Returns \c true if this key and \a key were not returned by the same insert(). */
        bool operator!=(const Key &key) const noexcept { return m_id != key.m_id; }
        /*! Swaps this key with \a other. */
        void swap(Key &other) noexcept { std::swap(m_id, other.m_id); }
        bool isValid() const noexcept;

    private:
        friend class QPixmapCache;
        quint64 m_id = 0;
    };

    static int cacheLimit();
    static void setCacheLimit(int n);
    static bool find(const QString &key, QPixmap *pixmap);
    static bool find(const Key &key, QPixmap *pixmap);
    static bool insert(const QString &key, const QPixmap &pixmap);
    static Key insert(const QPixmap &pixmap);
    static bool replace(const Key &key, const QPixmap &pixmap);
    static void remove(const QString &key);
    static void remove(const Key &key);
    static void clear();
};
