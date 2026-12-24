// MIT License - see LICENSE
#pragma once

// The transforms of Item.transform: Rotation, Scale and Translate.

#include <QtGui/qvectornd.h>
#include <QtQuick/qquickitem.h>

// Rotation: turns an item about an axis through an origin; about the x or y axis, seen in perspective.
class QQuickRotation : public QQuickTransform {
    Q_OBJECT
    Q_PROPERTY(QVector3D origin READ origin WRITE setOrigin NOTIFY originChanged)
    Q_PROPERTY(qreal angle READ angle WRITE setAngle NOTIFY angleChanged)
    Q_PROPERTY(QVector3D axis READ axis WRITE setAxis NOTIFY axisChanged)
    Q_PROPERTY(qreal distanceToPlane READ distanceToPlane WRITE setDistanceToPlane NOTIFY distanceToPlaneChanged)

public:
    explicit QQuickRotation(QObject *parent = nullptr);
    ~QQuickRotation() override;

    QVector3D origin() const { return m_origin; }
    void setOrigin(const QVector3D &origin);
    qreal angle() const { return m_angle; }
    void setAngle(qreal angle);
    QVector3D axis() const { return m_axis; }
    void setAxis(const QVector3D &axis);
    qreal distanceToPlane() const { return m_distanceToPlane; }
    void setDistanceToPlane(qreal distance);

    void applyTo(QMatrix4x4 *matrix) const override;

signals:
    void originChanged() { emitSignal(&QQuickRotation::originChanged); }
    void angleChanged() { emitSignal(&QQuickRotation::angleChanged); }
    void axisChanged() { emitSignal(&QQuickRotation::axisChanged); }
    void distanceToPlaneChanged() { emitSignal(&QQuickRotation::distanceToPlaneChanged); }

private:
    QVector3D m_origin;
    QVector3D m_axis = QVector3D(0, 0, 1);
    qreal m_angle = 0;
    qreal m_distanceToPlane = 1024;
};

// Scale: scales an item from an origin.
class QQuickScale : public QQuickTransform {
    Q_OBJECT
    Q_PROPERTY(QVector3D origin READ origin WRITE setOrigin NOTIFY originChanged)
    Q_PROPERTY(qreal xScale READ xScale WRITE setXScale NOTIFY xScaleChanged)
    Q_PROPERTY(qreal yScale READ yScale WRITE setYScale NOTIFY yScaleChanged)
    Q_PROPERTY(qreal zScale READ zScale WRITE setZScale NOTIFY zScaleChanged)

public:
    explicit QQuickScale(QObject *parent = nullptr);
    ~QQuickScale() override;

    QVector3D origin() const { return m_origin; }
    void setOrigin(const QVector3D &origin);
    qreal xScale() const { return m_xScale; }
    void setXScale(qreal scale);
    qreal yScale() const { return m_yScale; }
    void setYScale(qreal scale);
    qreal zScale() const { return m_zScale; }
    void setZScale(qreal scale);

    void applyTo(QMatrix4x4 *matrix) const override;

signals:
    void originChanged() { emitSignal(&QQuickScale::originChanged); }
    void xScaleChanged() { emitSignal(&QQuickScale::xScaleChanged); }
    void yScaleChanged() { emitSignal(&QQuickScale::yScaleChanged); }
    void zScaleChanged() { emitSignal(&QQuickScale::zScaleChanged); }
    void scaleChanged() { emitSignal(&QQuickScale::scaleChanged); }

private:
    QVector3D m_origin;
    qreal m_xScale = 1;
    qreal m_yScale = 1;
    qreal m_zScale = 1;
};

// Translate: moves an item by x and y.
class QQuickTranslate : public QQuickTransform {
    Q_OBJECT
    Q_PROPERTY(qreal x READ x WRITE setX NOTIFY xChanged)
    Q_PROPERTY(qreal y READ y WRITE setY NOTIFY yChanged)

public:
    explicit QQuickTranslate(QObject *parent = nullptr);
    ~QQuickTranslate() override;

    qreal x() const { return m_x; }
    void setX(qreal x);
    qreal y() const { return m_y; }
    void setY(qreal y);

    void applyTo(QMatrix4x4 *matrix) const override;

signals:
    void xChanged() { emitSignal(&QQuickTranslate::xChanged); }
    void yChanged() { emitSignal(&QQuickTranslate::yChanged); }

private:
    qreal m_x = 0;
    qreal m_y = 0;
};
