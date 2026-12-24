// MIT License - see LICENSE
#include "qquickborderimage_p.h"

#include "qquickimage_p.h"
#include "qsgpainternode_p.h"

#include <QtCore/qdebug.h>
#include <QtCore/qmargins.h>
#include <QtGui/qpainter.h>

#include <algorithm>
#include <cmath>
#include <vector>

/*
    BorderImage cuts its image into nine parts with the four lines of border: the corners are drawn at their size,
    the top and bottom edges fill the width between the corners as horizontalTileMode says, the left and right
    edges fill the height as verticalTileMode says, and the middle fills both ways. Stretch scales a part to fit;
    Repeat repeats it at its size from the left or top, cutting the last copy; Round repeats it a whole number of
    times, scaled to fit.
*/

QQuickScaleGrid::QQuickScaleGrid(QObject *parent) : QObject(parent) {}

QQuickScaleGrid::~QQuickScaleGrid() = default;

void QQuickScaleGrid::setLeft(int left) {
    if (m_left == left)
        return;
    m_left = left;
    emit leftBorderChanged();
    emit borderChanged();
}

void QQuickScaleGrid::setTop(int top) {
    if (m_top == top)
        return;
    m_top = top;
    emit topBorderChanged();
    emit borderChanged();
}

void QQuickScaleGrid::setRight(int right) {
    if (m_right == right)
        return;
    m_right = right;
    emit rightBorderChanged();
    emit borderChanged();
}

void QQuickScaleGrid::setBottom(int bottom) {
    if (m_bottom == bottom)
        return;
    m_bottom = bottom;
    emit bottomBorderChanged();
    emit borderChanged();
}

QQuickBorderImage::QQuickBorderImage(QQuickItem *parent) : QQuickItem(parent), m_border(new QQuickScaleGrid(this)) {
    setFlag(ItemHasContents);
    connect(m_border, &QQuickScaleGrid::borderChanged, this, [this] { update(); });
}

QQuickBorderImage::~QQuickBorderImage() = default;

void QQuickBorderImage::setSource(const QUrl &source) {
    if (m_source == source)
        return;
    m_source = source;
    emit sourceChanged(m_source);
    if (isComponentComplete())
        reload();
}

void QQuickBorderImage::setHorizontalTileMode(TileMode mode) {
    if (m_horizontalTileMode == mode)
        return;
    m_horizontalTileMode = mode;
    update();
    emit horizontalTileModeChanged();
}

void QQuickBorderImage::setVerticalTileMode(TileMode mode) {
    if (m_verticalTileMode == mode)
        return;
    m_verticalTileMode = mode;
    update();
    emit verticalTileModeChanged();
}

QSize QQuickBorderImage::sourceSize() const { return m_sourceSize.isValid() ? m_sourceSize : m_image.size(); }

void QQuickBorderImage::setSourceSize(const QSize &size) {
    if (m_sourceSize == size)
        return;
    m_sourceSize = size;
    emit sourceSizeChanged();
    if (isComponentComplete())
        reload();
}

void QQuickBorderImage::resetSourceSize() { setSourceSize(QSize()); }

void QQuickBorderImage::setAsynchronous(bool asynchronous) {
    if (m_async == asynchronous)
        return;
    m_async = asynchronous;
    emit asynchronousChanged();
}

void QQuickBorderImage::setCache(bool cache) {
    if (m_cache == cache)
        return;
    m_cache = cache;
    emit cacheChanged();
}

void QQuickBorderImage::setMirror(bool mirror) {
    if (m_mirror == mirror)
        return;
    m_mirror = mirror;
    update();
    emit mirrorChanged();
}

void QQuickBorderImage::componentComplete() {
    QQuickItem::componentComplete();
    reload();
}

void QQuickBorderImage::setStatus(Status status) {
    if (m_status == status)
        return;
    const qreal oldProgress = progress();
    m_status = status;
    emit statusChanged(status);
    if (!qFuzzyCompare(oldProgress + 1, progress() + 1))
        emit progressChanged(progress());
}

void QQuickBorderImage::reload() {
    const QSize oldSize = sourceSize();
    if (m_source.isEmpty()) {
        m_image = QImage();
        setImplicitSize(0, 0);
        setStatus(Null);
    } else {
        QString error;
        m_image = QQuickImage::load(m_source, m_sourceSize, &error);
        if (m_image.isNull()) {
            qWarning().noquote() << "BorderImage:" << error;
            setImplicitSize(0, 0);
            setStatus(Error);
        } else {
            setImplicitSize(m_image.width(), m_image.height());
            setStatus(Ready);
        }
    }
    if (sourceSize() != oldSize)
        emit sourceSizeChanged();
    update();
}

namespace {

// One copy of a part of the image along one axis: where it comes from in the image and where it goes.
struct Span {
    qreal source;
    qreal sourceLength;
    qreal target;
    qreal targetLength;
};

// The copies that fill `targetLength` from `target` with the part of the image from `source`, `sourceLength` long.
std::vector<Span> spans(qreal source, qreal sourceLength, qreal target, qreal targetLength,
                        QQuickBorderImage::TileMode mode) {
    std::vector<Span> out;
    if (sourceLength <= 0 || targetLength <= 0)
        return out;
    switch (mode) {
    case QQuickBorderImage::Stretch:
        out.push_back({source, sourceLength, target, targetLength});
        break;
    case QQuickBorderImage::Repeat: {
        const int n = static_cast<int>(std::ceil(targetLength / sourceLength - 1e-6));
        for (int i = 0; i < n; ++i) {
            const qreal at = sourceLength * i;
            const qreal length = std::min(sourceLength, targetLength - at);
            out.push_back({source, length, target + at, length});
        }
        break;
    }
    case QQuickBorderImage::Round: {
        const int n = std::max(1, static_cast<int>(std::lround(targetLength / sourceLength)));
        const qreal length = targetLength / n;
        for (int i = 0; i < n; ++i)
            out.push_back({source, sourceLength, target + length * i, length});
        break;
    }
    }
    return out;
}

} // namespace

void QQuickBorderImage::paintNinePatch(QPainter *painter, const QImage &image, const QRectF &target,
                                       const QMargins &margins, TileMode horizontal, TileMode vertical, bool smooth) {
    if (image.isNull() || target.isEmpty())
        return;
    const qreal sw = image.width();
    const qreal sh = image.height();
    // The borders, no wider than the image, and shrunk together when the item is too small for them.
    qreal l = std::clamp<qreal>(margins.left(), 0, sw);
    qreal r = std::clamp<qreal>(margins.right(), 0, sw - l);
    qreal t = std::clamp<qreal>(margins.top(), 0, sh);
    qreal b = std::clamp<qreal>(margins.bottom(), 0, sh - t);
    qreal tl = l;
    qreal tr = r;
    qreal tt = t;
    qreal tb = b;
    if (tl + tr > target.width() && tl + tr > 0) {
        const qreal k = target.width() / (tl + tr);
        tl *= k;
        tr *= k;
    }
    if (tt + tb > target.height() && tt + tb > 0) {
        const qreal k = target.height() / (tt + tb);
        tt *= k;
        tb *= k;
    }
    const qreal tw = target.width() - tl - tr;
    const qreal th = target.height() - tt - tb;
    // Columns and rows: the corner, the edge (tiled) and the other corner.
    std::vector<Span> columns;
    if (l > 0)
        columns.push_back({0, l, target.left(), tl});
    for (const Span &s : spans(l, sw - l - r, target.left() + tl, tw, horizontal))
        columns.push_back(s);
    if (r > 0)
        columns.push_back({sw - r, r, target.right() - tr, tr});
    std::vector<Span> rows;
    if (t > 0)
        rows.push_back({0, t, target.top(), tt});
    for (const Span &s : spans(t, sh - t - b, target.top() + tt, th, vertical))
        rows.push_back(s);
    if (b > 0)
        rows.push_back({sh - b, b, target.bottom() - tb, tb});
    painter->save();
    painter->setRenderHint(QPainter::SmoothPixmapTransform, smooth);
    for (const Span &row : rows) {
        for (const Span &column : columns) {
            if (column.targetLength <= 0 || row.targetLength <= 0)
                continue;
            painter->drawImage(QRectF(column.target, row.target, column.targetLength, row.targetLength), image,
                               QRectF(column.source, row.source, column.sourceLength, row.sourceLength));
        }
    }
    painter->restore();
}

QSGNode *QQuickBorderImage::updatePaintNode(QSGNode *oldNode, UpdatePaintNodeData *) {
    if (m_image.isNull() || width() <= 0 || height() <= 0) {
        delete oldNode;
        return nullptr;
    }
    auto *node = static_cast<QtQuickPrivate::FunctionNode *>(oldNode);
    if (!node)
        node = new QtQuickPrivate::FunctionNode(nullptr);
    const QRectF bounds(0, 0, width(), height());
    const QImage image = m_image;
    const QMargins margins(m_border->left(), m_border->top(), m_border->right(), m_border->bottom());
    const TileMode horizontal = m_horizontalTileMode;
    const TileMode vertical = m_verticalTileMode;
    const bool mirrored = m_mirror;
    const bool smoothScale = smooth();
    node->setFunction([=](QPainter *p) {
        if (mirrored) {
            p->save();
            p->translate(bounds.width(), 0);
            p->scale(-1, 1);
        }
        paintNinePatch(p, image, bounds, margins, horizontal, vertical, smoothScale);
        if (mirrored)
            p->restore();
    });
    return node;
}

#include "moc_qquickborderimage_p.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
