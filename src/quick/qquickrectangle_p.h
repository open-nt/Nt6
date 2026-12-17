// MIT License - see LICENSE
#pragma once

#include <QtCore/qpointer.h>
#include <QtGui/qcolor.h>
#include <QtQml/qqmllist.h>
#include <QtQuick/qquickitem.h>

// border.width and border.color of a Rectangle.
class QQuickPen : public QObject {
    Q_OBJECT
    Q_PROPERTY(qreal width READ width WRITE setWidth NOTIFY widthChanged)
    Q_PROPERTY(QColor color READ color WRITE setColor NOTIFY colorChanged)
    Q_PROPERTY(bool pixelAligned READ pixelAligned WRITE setPixelAligned NOTIFY pixelAlignedChanged)

public:
    explicit QQuickPen(QObject *parent = nullptr);
    ~QQuickPen() override;
    qreal width() const { return m_width; }
    void setWidth(qreal width);
    QColor color() const { return m_color; }
    void setColor(const QColor &color);
    bool pixelAligned() const { return m_pixelAligned; }
    void setPixelAligned(bool aligned);
    bool isValid() const { return m_width > 0 && m_color.alpha() > 0; }

signals:
    void widthChanged() { emitSignal(&QQuickPen::widthChanged); }
    void colorChanged() { emitSignal(&QQuickPen::colorChanged); }
    void pixelAlignedChanged() { emitSignal(&QQuickPen::pixelAlignedChanged); }
    void penChanged() { emitSignal(&QQuickPen::penChanged); }

private:
    qreal m_width = 1;
    QColor m_color = Qt::black;
    bool m_pixelAligned = true;
};

class QQuickGradientStop : public QObject {
    Q_OBJECT
    Q_PROPERTY(qreal position READ position WRITE setPosition)
    Q_PROPERTY(QColor color READ color WRITE setColor)

public:
    explicit QQuickGradientStop(QObject *parent = nullptr);
    ~QQuickGradientStop() override;
    qreal position() const { return m_position; }
    void setPosition(qreal position);
    QColor color() const { return m_color; }
    void setColor(const QColor &color);

private:
    void changed();
    qreal m_position = 0;
    QColor m_color;
};

class QQuickGradient : public QObject {
    Q_OBJECT
    Q_PROPERTY(QQmlListProperty<QQuickGradientStop> stops READ stops)
    Q_PROPERTY(Orientation orientation READ orientation WRITE setOrientation NOTIFY orientationChanged)
    Q_CLASSINFO("DefaultProperty", "stops")

public:
    enum Orientation { Vertical = Qt::Vertical, Horizontal = Qt::Horizontal };
    Q_ENUM(Orientation)

    explicit QQuickGradient(QObject *parent = nullptr);
    ~QQuickGradient() override;
    QQmlListProperty<QQuickGradientStop> stops();
    Orientation orientation() const { return m_orientation; }
    void setOrientation(Orientation orientation);
    const QList<QQuickGradientStop *> &stopList() const { return m_stops; }

signals:
    void updated() { emitSignal(&QQuickGradient::updated); }
    void orientationChanged() { emitSignal(&QQuickGradient::orientationChanged); }

private:
    QList<QQuickGradientStop *> m_stops;
    Orientation m_orientation = Vertical;
};

class QQuickRectangle : public QQuickItem {
    Q_OBJECT
    Q_PROPERTY(QColor color READ color WRITE setColor NOTIFY colorChanged)
    Q_PROPERTY(QQuickGradient *gradient READ gradient WRITE setGradient RESET resetGradient)
    Q_PROPERTY(QQuickPen *border READ border CONSTANT)
    Q_PROPERTY(qreal radius READ radius WRITE setRadius NOTIFY radiusChanged)
    Q_PROPERTY(qreal topLeftRadius READ topLeftRadius WRITE setTopLeftRadius RESET resetTopLeftRadius NOTIFY
                   topLeftRadiusChanged)
    Q_PROPERTY(qreal topRightRadius READ topRightRadius WRITE setTopRightRadius RESET resetTopRightRadius NOTIFY
                   topRightRadiusChanged)
    Q_PROPERTY(qreal bottomLeftRadius READ bottomLeftRadius WRITE setBottomLeftRadius RESET resetBottomLeftRadius NOTIFY
                   bottomLeftRadiusChanged)
    Q_PROPERTY(qreal bottomRightRadius READ bottomRightRadius WRITE setBottomRightRadius RESET resetBottomRightRadius
                   NOTIFY bottomRightRadiusChanged)

public:
    explicit QQuickRectangle(QQuickItem *parent = nullptr);
    ~QQuickRectangle() override;

    QColor color() const { return m_color; }
    void setColor(const QColor &color);
    QQuickGradient *gradient() const { return m_gradient; }
    void setGradient(QQuickGradient *gradient);
    void resetGradient() { setGradient(nullptr); }
    QQuickPen *border();
    qreal radius() const { return m_radius; }
    void setRadius(qreal radius);
    qreal topLeftRadius() const { return m_corners[0] < 0 ? m_radius : m_corners[0]; }
    void setTopLeftRadius(qreal r) { setCorner(0, r); }
    void resetTopLeftRadius() { setCorner(0, -1); }
    qreal topRightRadius() const { return m_corners[1] < 0 ? m_radius : m_corners[1]; }
    void setTopRightRadius(qreal r) { setCorner(1, r); }
    void resetTopRightRadius() { setCorner(1, -1); }
    qreal bottomLeftRadius() const { return m_corners[2] < 0 ? m_radius : m_corners[2]; }
    void setBottomLeftRadius(qreal r) { setCorner(2, r); }
    void resetBottomLeftRadius() { setCorner(2, -1); }
    qreal bottomRightRadius() const { return m_corners[3] < 0 ? m_radius : m_corners[3]; }
    void setBottomRightRadius(qreal r) { setCorner(3, r); }
    void resetBottomRightRadius() { setCorner(3, -1); }

signals:
    void colorChanged() { emitSignal(&QQuickRectangle::colorChanged); }
    void radiusChanged() { emitSignal(&QQuickRectangle::radiusChanged); }
    void topLeftRadiusChanged() { emitSignal(&QQuickRectangle::topLeftRadiusChanged); }
    void topRightRadiusChanged() { emitSignal(&QQuickRectangle::topRightRadiusChanged); }
    void bottomLeftRadiusChanged() { emitSignal(&QQuickRectangle::bottomLeftRadiusChanged); }
    void bottomRightRadiusChanged() { emitSignal(&QQuickRectangle::bottomRightRadiusChanged); }

protected:
    QSGNode *updatePaintNode(QSGNode *oldNode, UpdatePaintNodeData *data) override;

private:
    void setCorner(int corner, qreal radius);
    void changed() { update(); }

    QColor m_color = Qt::white;
    QPointer<QQuickGradient> m_gradient;
    QQuickPen *m_border = nullptr;
    qreal m_radius = 0;
    qreal m_corners[4] = {-1, -1, -1, -1};
};
