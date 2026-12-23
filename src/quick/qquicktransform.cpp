// MIT License - see LICENSE
#include "qquicktransform_p.h"

#include "qquickitem_p.h"

#include <QtGui/qmatrix4x4.h>

/*!
    \class QQuickTransform
    \inmodule NtQuick
    \brief The QQuickTransform class is the base of the transformations of Item.transform.

    In QML, \c Rotation, \c Scale and \c Translate are transforms. An item applies those of its \c transform list in
    order, after its own scale and rotation and before its position:

    \code
    Rectangle {
        width: 100; height: 100
        transform: Rotation { origin.x: 50; origin.y: 50; axis { x: 0; y: 1; z: 0 } angle: 60 }
    }
    \endcode

    A subclass describes its transformation in applyTo() and calls update() whenever it changes.

    \differences
    There are no \c Shear and \c Matrix4x4 transforms. A rotation about the x or y axis is drawn in perspective as
    a 2D projective transformation, which the software renderer draws as QPainter does.
    \enddifferences

    \since Nt 6.5
    \sa QQuickItem::transform()
*/

/*!
    Constructs a transform with the given \a parent.
*/
QQuickTransform::QQuickTransform(QObject *parent) : QObject(parent) {}

/*!
    Destroys the transform and takes it out of the items it transforms.
*/
QQuickTransform::~QQuickTransform() {
    const QList<QQuickItem *> items = std::exchange(m_items, {});
    for (QQuickItem *item : items) {
        QQuickItemPrivate *d = QQuickItemPrivate::get(item);
        d->transforms.removeAll(this);
        d->transformChanged();
    }
}

/*!
    Adds the transform at the end of the transforms of \a item.
*/
void QQuickTransform::appendToItem(QQuickItem *item) {
    if (!item)
        return;
    QQuickItemPrivate *d = QQuickItemPrivate::get(item);
    if (d->transforms.contains(this))
        d->transforms.removeAll(this);
    else
        m_items.append(item);
    d->transforms.append(this);
    d->transformChanged();
}

/*!
    Adds the transform at the beginning of the transforms of \a item.
*/
void QQuickTransform::prependToItem(QQuickItem *item) {
    if (!item)
        return;
    QQuickItemPrivate *d = QQuickItemPrivate::get(item);
    if (d->transforms.contains(this))
        d->transforms.removeAll(this);
    else
        m_items.append(item);
    d->transforms.prepend(this);
    d->transformChanged();
}

/*!
    \fn void QQuickTransform::applyTo(QMatrix4x4 *matrix) const

    Multiplies \a matrix by the transformation, which acts on points before what \a matrix already holds.
*/

/*!
    Tells the items that use the transform that it changed, so that they are drawn and placed again.
*/
void QQuickTransform::update() {
    for (QQuickItem *item : std::as_const(m_items))
        QQuickItemPrivate::get(item)->transformChanged();
}

// ---- Rotation ----

QQuickRotation::QQuickRotation(QObject *parent) : QQuickTransform(parent) {}

QQuickRotation::~QQuickRotation() = default;

void QQuickRotation::setOrigin(const QVector3D &origin) {
    if (m_origin == origin)
        return;
    m_origin = origin;
    update();
    emit originChanged();
}

void QQuickRotation::setAngle(qreal angle) {
    if (m_angle == angle)
        return;
    m_angle = angle;
    update();
    emit angleChanged();
}

void QQuickRotation::setAxis(const QVector3D &axis) {
    if (m_axis == axis)
        return;
    m_axis = axis;
    update();
    emit axisChanged();
}

void QQuickRotation::setDistanceToPlane(qreal distance) {
    if (m_distanceToPlane == distance)
        return;
    m_distanceToPlane = distance;
    update();
    emit distanceToPlaneChanged();
}

void QQuickRotation::applyTo(QMatrix4x4 *matrix) const {
    if (m_angle == 0 || m_axis.isNull())
        return;
    QTransform turn;
    const bool onlyX = m_axis.y() == 0 && m_axis.z() == 0;
    const bool onlyY = m_axis.x() == 0 && m_axis.z() == 0;
    const bool onlyZ = m_axis.x() == 0 && m_axis.y() == 0;
    const qreal direction = (onlyX ? m_axis.x() : onlyY ? m_axis.y() : m_axis.z()) < 0 ? -1 : 1;
    if (onlyZ) {
        turn.rotate(m_angle * direction);
    } else if ((onlyX || onlyY) && m_distanceToPlane != 0) {
        turn.rotate(m_angle * direction, onlyX ? Qt::XAxis : Qt::YAxis, m_distanceToPlane);
    } else {
        QMatrix4x4 r;
        r.rotate(static_cast<float>(m_angle), m_axis);
        turn = r.toTransform(static_cast<float>(m_distanceToPlane));
    }
    QTransform t;
    t.translate(static_cast<qreal>(m_origin.x()), static_cast<qreal>(m_origin.y()));
    t = turn * t;
    t.translate(-static_cast<qreal>(m_origin.x()), -static_cast<qreal>(m_origin.y()));
    *matrix *= QMatrix4x4(t);
}

// ---- Scale ----

QQuickScale::QQuickScale(QObject *parent) : QQuickTransform(parent) {}

QQuickScale::~QQuickScale() = default;

void QQuickScale::setOrigin(const QVector3D &origin) {
    if (m_origin == origin)
        return;
    m_origin = origin;
    update();
    emit originChanged();
}

void QQuickScale::setXScale(qreal scale) {
    if (m_xScale == scale)
        return;
    m_xScale = scale;
    update();
    emit xScaleChanged();
    emit scaleChanged();
}

void QQuickScale::setYScale(qreal scale) {
    if (m_yScale == scale)
        return;
    m_yScale = scale;
    update();
    emit yScaleChanged();
    emit scaleChanged();
}

void QQuickScale::setZScale(qreal scale) {
    if (m_zScale == scale)
        return;
    m_zScale = scale;
    update();
    emit zScaleChanged();
    emit scaleChanged();
}

void QQuickScale::applyTo(QMatrix4x4 *matrix) const {
    QTransform t;
    t.translate(static_cast<qreal>(m_origin.x()), static_cast<qreal>(m_origin.y()));
    t.scale(m_xScale, m_yScale);
    t.translate(-static_cast<qreal>(m_origin.x()), -static_cast<qreal>(m_origin.y()));
    *matrix *= QMatrix4x4(t);
}

// ---- Translate ----

QQuickTranslate::QQuickTranslate(QObject *parent) : QQuickTransform(parent) {}

QQuickTranslate::~QQuickTranslate() = default;

void QQuickTranslate::setX(qreal x) {
    if (m_x == x)
        return;
    m_x = x;
    update();
    emit xChanged();
}

void QQuickTranslate::setY(qreal y) {
    if (m_y == y)
        return;
    m_y = y;
    update();
    emit yChanged();
}

void QQuickTranslate::applyTo(QMatrix4x4 *matrix) const { *matrix *= QMatrix4x4(QTransform::fromTranslate(m_x, m_y)); }

#include "moc_qquicktransform_p.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
