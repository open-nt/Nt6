// MIT License - see LICENSE
//
// The tiles of a map, decoded and drawn with QPainter: what QGeoMapWidget and the Map type of the QtLocation QML
// module share. Header only, since Nt Location does not depend on Nt GUI; the libraries that draw include it. Not
// part of the public API.
#pragma once

#include "qgeotilefetcher_p.h"

#include <QtCore/qsize.h>
#include <QtGui/qcolor.h>
#include <QtGui/qimage.h>
#include <QtGui/qpainter.h>

#include <algorithm>
#include <utility>
#include <vector>

namespace QtLocationPrivate {

class TiledMap {
public:
    explicit TiledMap(QObject *owner) : fetcher(owner) {
        fetcher.arrived = [this](const TileKey &key, const QByteArray &data) {
            const QImage image = QImage::fromData(data);
            if (image.isNull())
                return false;
            m_tiles[key] = Tile{image, ++m_clock};
            return true;
        };
        fetcher.finished = [this] {
            if (changed)
                changed();
            if (fetcher.pendingCount() == 0 && loaded)
                loaded();
        };
    }

    TileFetcher fetcher;
    // Called when a download ends, so that the map is drawn again.
    std::function<void()> changed;
    // Called when the last download ends.
    std::function<void()> loaded;

    static constexpr std::size_t kMaxCachedTiles = 768;

    // The integer zoom of the tiles drawn at a zoom level.
    static int tileZoom(double zoom) { return qBound(0, static_cast<int>(std::lround(zoom)), kMaxTileZoom); }

    // Drops the tiles in memory; they are read again from disk or the server when they are next shown.
    void clear() {
        m_tiles.clear();
        fetcher.clearFailed();
    }

    // Reads from disk or starts downloading the tiles that a view of `size` around `center` shows.
    void requestVisible(const QGeoCoordinate &center, double zoom, const QSizeF &size) {
        if (size.width() <= 0 || size.height() <= 0)
            return;
        const int z = tileZoom(zoom);
        const int n = 1 << z;
        const double scale = std::pow(2.0, zoom - z);
        const QPointF topLeft = (project(center, zoom) - QPointF(size.width() / 2.0, size.height() / 2.0)) / scale;
        const int x0 = static_cast<int>(std::floor(topLeft.x() / kTileSize));
        const int x1 = static_cast<int>(std::floor((topLeft.x() + size.width() / scale) / kTileSize));
        const int y0 = std::max(0, static_cast<int>(std::floor(topLeft.y() / kTileSize)));
        const int y1 = std::min(n - 1, static_cast<int>(std::floor((topLeft.y() + size.height() / scale) / kTileSize)));
        std::set<TileKey> visible;
        for (int x = x0; x <= x1 && x - x0 <= n; ++x)
            for (int y = y0; y <= y1; ++y)
                visible.insert(TileKey{z, wrapIndex(x, n), y});
        for (const TileKey &key : visible) {
            auto cached = m_tiles.find(key);
            if (cached != m_tiles.end()) {
                cached->second.used = ++m_clock;
                continue;
            }
            if (fetcher.isPending(key) || fetcher.hasFailed(key))
                continue;
            const QByteArray data = fetcher.readFromDisk(key);
            if (!data.isEmpty()) {
                const QImage image = QImage::fromData(data);
                if (!image.isNull()) {
                    m_tiles[key] = Tile{image, ++m_clock};
                    continue;
                }
            }
            fetcher.download(key);
        }
        // Keep memory bounded: drop the tiles used longest ago that are not on screen.
        if (m_tiles.size() > kMaxCachedTiles) {
            std::vector<std::pair<quint64, TileKey>> order;
            for (const auto &entry : m_tiles) {
                if (!visible.count(entry.first))
                    order.emplace_back(entry.second.used, entry.first);
            }
            std::sort(order.begin(), order.end(),
                      [](const std::pair<quint64, TileKey> &a, const std::pair<quint64, TileKey> &b) {
                          return a.first < b.first;
                      });
            for (std::size_t i = 0; i < order.size() && m_tiles.size() > kMaxCachedTiles; ++i)
                m_tiles.erase(order[i].second);
        }
    }

    // Draws the tiles of a view of `size` around `center`. A tile that is not in memory yet is stood in for by
    // the part of a tile of a lower level that is.
    void draw(QPainter &painter, const QGeoCoordinate &center, double zoom, const QSizeF &size) const {
        const int z = tileZoom(zoom);
        const int n = 1 << z;
        const double scale = std::pow(2.0, zoom - z);
        const double tileOnScreen = kTileSize * scale;
        const QPointF topLeft = project(center, zoom) - QPointF(size.width() / 2.0, size.height() / 2.0);
        const int x0 = static_cast<int>(std::floor(topLeft.x() / tileOnScreen));
        const int x1 = static_cast<int>(std::floor((topLeft.x() + size.width()) / tileOnScreen));
        const int y0 = std::max(0, static_cast<int>(std::floor(topLeft.y() / tileOnScreen)));
        const int y1 = std::min(n - 1, static_cast<int>(std::floor((topLeft.y() + size.height()) / tileOnScreen)));
        for (int x = x0; x <= x1 && x - x0 <= n; ++x) {
            for (int y = y0; y <= y1; ++y) {
                const QRectF target(x * tileOnScreen - topLeft.x(), y * tileOnScreen - topLeft.y(), tileOnScreen,
                                    tileOnScreen);
                const int wx = wrapIndex(x, n);
                const auto it = m_tiles.find(TileKey{z, wx, y});
                if (it != m_tiles.end()) {
                    painter.drawImage(target, it->second.image);
                    continue;
                }
                for (int k = 1; k <= 6 && k <= z; ++k) {
                    const auto parent = m_tiles.find(TileKey{z - k, wx >> k, y >> k});
                    if (parent == m_tiles.end())
                        continue;
                    const QImage &image = parent->second.image;
                    const double part = static_cast<double>(image.width()) / (1 << k);
                    const QRectF source((wx & ((1 << k) - 1)) * part, (y & ((1 << k) - 1)) * part, part, part);
                    painter.drawImage(target, image, source);
                    break;
                }
            }
        }
    }

private:
    struct Tile {
        QImage image;
        quint64 used = 0;
    };

    std::map<TileKey, Tile> m_tiles;
    quint64 m_clock = 0;
};

} // namespace QtLocationPrivate
