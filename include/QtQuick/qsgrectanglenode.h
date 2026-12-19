// MIT License - see LICENSE
#pragma once

#include <QtGui/qcolor.h>
#include <QtQuick/qsgnode.h>

class QSGRectangleNode : public QSGGeometryNode {
public:
    ~QSGRectangleNode() override;

    virtual void setRect(const QRectF &rect) = 0;
    void setRect(qreal x, qreal y, qreal w, qreal h) { setRect(QRectF(x, y, w, h)); }
    virtual QRectF rect() const = 0;

    virtual void setColor(const QColor &color) = 0;
    virtual QColor color() const = 0;
};
