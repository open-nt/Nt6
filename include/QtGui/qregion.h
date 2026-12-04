// MIT License - see LICENSE
#pragma once

#include <QtCore/qpoint.h>
#include <QtCore/qrect.h>

#include <iterator>
#include <vector>

class QRegion {
public:
    using const_iterator = const QRect *;
    using const_reverse_iterator = std::reverse_iterator<const_iterator>;

    QRegion() = default;
    QRegion(const QRect &rect);
    QRegion(int x, int y, int w, int h);

    bool isEmpty() const noexcept { return m_rects.empty(); }
    bool isNull() const noexcept { return m_rects.empty(); }
    QRect boundingRect() const noexcept;
    std::vector<QRect> rects() const { return m_rects; }
    int rectCount() const noexcept { return static_cast<int>(m_rects.size()); }
    const_iterator begin() const noexcept { return m_rects.data(); }
    const_iterator cbegin() const noexcept { return begin(); }
    const_iterator end() const noexcept { return m_rects.data() + m_rects.size(); }
    const_iterator cend() const noexcept { return end(); }
    const_reverse_iterator rbegin() const noexcept { return const_reverse_iterator(end()); }
    const_reverse_iterator crbegin() const noexcept { return rbegin(); }
    const_reverse_iterator rend() const noexcept { return const_reverse_iterator(begin()); }
    const_reverse_iterator crend() const noexcept { return rend(); }
    bool contains(const QPoint &point) const noexcept;
    bool intersects(const QRect &rect) const noexcept;

    QRegion united(const QRect &rect) const;
    QRegion united(const QRegion &other) const;
    QRegion intersected(const QRect &rect) const;
    QRegion intersected(const QRegion &other) const;
    QRegion subtracted(const QRegion &other) const;
    QRegion xored(const QRegion &other) const;
    QRegion operator-(const QRegion &other) const { return subtracted(other); }
    QRegion operator^(const QRegion &other) const { return xored(other); }
    QRegion &operator-=(const QRegion &other) { return *this = subtracted(other); }
    QRegion translated(int dx, int dy) const;
    QRegion translated(const QPoint &offset) const { return translated(offset.x(), offset.y()); }
    void translate(int dx, int dy);

    QRegion &operator+=(const QRect &rect);
    QRegion &operator+=(const QRegion &other);
    QRegion operator+(const QRect &rect) const { return united(rect); }
    QRegion operator+(const QRegion &other) const { return united(other); }
    QRegion operator&(const QRect &rect) const { return intersected(rect); }
    QRegion operator&(const QRegion &other) const { return intersected(other); }
    QRegion &operator&=(const QRect &rect);

    friend bool operator==(const QRegion &a, const QRegion &b) { return a.m_rects == b.m_rects; }
    friend bool operator!=(const QRegion &a, const QRegion &b) { return !(a == b); }

private:
    std::vector<QRect> m_rects;
};
