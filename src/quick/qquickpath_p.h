// MIT License - see LICENSE
#pragma once

// The Path type of QtQuick and its elements: PathMove, PathLine, PathQuad, PathCubic, PathArc, PathAngleArc,
// PathCurve, PathSvg, PathPolyline, PathMultiline, PathRectangle, PathText, PathAttribute and PathPercent. Shape
// draws them (qquickshapes_p.h); each element adds itself to a QPainterPath.

#include <QtCore/qobject.h>
#include <QtCore/qpoint.h>
#include <QtCore/qsize.h>
#include <QtCore/qvariant.h>
#include <QtGui/qfont.h>
#include <QtGui/qpainterpath.h>
#include <QtQml/qqmllist.h>

#include <limits>

class QQuickPath;

namespace QtQuickPrivate {

// Adds an SVG path ("M 0 0 L 10 10 A 5 5 0 0 1 20 20 Z") to `path`; returns false when the data has an error,
// after adding what came before it, as browsers do.
bool addSvgPath(QPainterPath *path, const QString &data);

// Adds the elliptical arc of SVG from the current position of `path` to `to`.
void addSvgArc(QPainterPath *path, qreal rx, qreal ry, qreal xAxisRotation, bool largeArc, bool sweep,
               const QPointF &to);

// Adds the arc of an ellipse centred at `c` with radii `rx` and `ry`, turned by `phi` (radians), from angle `t1`
// through `dt` (radians, positive towards +y), as cubic Beziers of at most a quarter turn each.
void addEllipticArc(QPainterPath *path, const QPointF &c, qreal rx, qreal ry, qreal phi, qreal t1, qreal dt);

// Reads points from a QPolygonF, a list of QPointF or of objects with x and y.
QList<QPointF> toPointList(const QVariant &value);

} // namespace QtQuickPrivate

// What is known while a path is built: where it is, and where the elements before and after a curve are.
struct QQuickPathContext {
    QPointF start;
    QPointF current;
    QList<QPointF> curvePoints; // the points of a run of PathCurve elements, for Catmull-Rom splines
};

class QQuickPathElement : public QObject {
    Q_OBJECT

public:
    explicit QQuickPathElement(QObject *parent = nullptr);
    ~QQuickPathElement() override;

    // Adds the element to `path`, from the current position in `context`.
    virtual void addToPath(QPainterPath *path, QQuickPathContext *context);
    // True for the elements that draw: PathAttribute and PathPercent only describe a PathView.
    virtual bool isDrawing() const { return true; }

signals:
    void changed() { emitSignal(&QQuickPathElement::changed); }
};

class QQuickPathAttribute : public QQuickPathElement {
    Q_OBJECT
    Q_PROPERTY(QString name READ name WRITE setName NOTIFY nameChanged)
    Q_PROPERTY(qreal value READ value WRITE setValue NOTIFY valueChanged)

public:
    explicit QQuickPathAttribute(QObject *parent = nullptr);
    ~QQuickPathAttribute() override;
    QString name() const { return m_name; }
    void setName(const QString &name);
    qreal value() const { return m_value; }
    void setValue(qreal value);
    bool isDrawing() const override { return false; }

signals:
    void nameChanged() { emitSignal(&QQuickPathAttribute::nameChanged); }
    void valueChanged() { emitSignal(&QQuickPathAttribute::valueChanged); }

private:
    QString m_name;
    qreal m_value = 0;
};

class QQuickPathPercent : public QQuickPathElement {
    Q_OBJECT
    Q_PROPERTY(qreal value READ value WRITE setValue NOTIFY valueChanged)

public:
    explicit QQuickPathPercent(QObject *parent = nullptr);
    ~QQuickPathPercent() override;
    qreal value() const { return m_value; }
    void setValue(qreal value);
    bool isDrawing() const override { return false; }

signals:
    void valueChanged() { emitSignal(&QQuickPathPercent::valueChanged); }

private:
    qreal m_value = 0;
};

// The elements that end at a point: x and y, or relativeX and relativeY from where the path is.
class QQuickCurve : public QQuickPathElement {
    Q_OBJECT
    Q_PROPERTY(qreal x READ x WRITE setX NOTIFY xChanged)
    Q_PROPERTY(qreal y READ y WRITE setY NOTIFY yChanged)
    Q_PROPERTY(qreal relativeX READ relativeX WRITE setRelativeX NOTIFY relativeXChanged)
    Q_PROPERTY(qreal relativeY READ relativeY WRITE setRelativeY NOTIFY relativeYChanged)

public:
    explicit QQuickCurve(QObject *parent = nullptr);
    ~QQuickCurve() override;
    qreal x() const { return m_x; }
    void setX(qreal x);
    qreal y() const { return m_y; }
    void setY(qreal y);
    qreal relativeX() const { return m_relativeX; }
    void setRelativeX(qreal x);
    qreal relativeY() const { return m_relativeY; }
    void setRelativeY(qreal y);

    // Where the element ends, from `from`.
    QPointF endPoint(const QPointF &from) const;

signals:
    void xChanged() { emitSignal(&QQuickCurve::xChanged); }
    void yChanged() { emitSignal(&QQuickCurve::yChanged); }
    void relativeXChanged() { emitSignal(&QQuickCurve::relativeXChanged); }
    void relativeYChanged() { emitSignal(&QQuickCurve::relativeYChanged); }

protected:
    // A coordinate: the absolute one if set, else the relative one from `from` if set, else `from`.
    static qreal resolve(qreal absolute, qreal relative, qreal from);

private:
    qreal m_x = std::numeric_limits<qreal>::quiet_NaN();
    qreal m_y = std::numeric_limits<qreal>::quiet_NaN();
    qreal m_relativeX = std::numeric_limits<qreal>::quiet_NaN();
    qreal m_relativeY = std::numeric_limits<qreal>::quiet_NaN();
};

class QQuickPathMove : public QQuickCurve {
    Q_OBJECT

public:
    explicit QQuickPathMove(QObject *parent = nullptr);
    ~QQuickPathMove() override;
    void addToPath(QPainterPath *path, QQuickPathContext *context) override;
};

class QQuickPathLine : public QQuickCurve {
    Q_OBJECT

public:
    explicit QQuickPathLine(QObject *parent = nullptr);
    ~QQuickPathLine() override;
    void addToPath(QPainterPath *path, QQuickPathContext *context) override;
};

class QQuickPathQuad : public QQuickCurve {
    Q_OBJECT
    Q_PROPERTY(qreal controlX READ controlX WRITE setControlX NOTIFY controlXChanged)
    Q_PROPERTY(qreal controlY READ controlY WRITE setControlY NOTIFY controlYChanged)
    Q_PROPERTY(qreal relativeControlX READ relativeControlX WRITE setRelativeControlX NOTIFY relativeControlXChanged)
    Q_PROPERTY(qreal relativeControlY READ relativeControlY WRITE setRelativeControlY NOTIFY relativeControlYChanged)

public:
    explicit QQuickPathQuad(QObject *parent = nullptr);
    ~QQuickPathQuad() override;
    qreal controlX() const { return m_controlX; }
    void setControlX(qreal x);
    qreal controlY() const { return m_controlY; }
    void setControlY(qreal y);
    qreal relativeControlX() const { return m_relativeControlX; }
    void setRelativeControlX(qreal x);
    qreal relativeControlY() const { return m_relativeControlY; }
    void setRelativeControlY(qreal y);
    void addToPath(QPainterPath *path, QQuickPathContext *context) override;

signals:
    void controlXChanged() { emitSignal(&QQuickPathQuad::controlXChanged); }
    void controlYChanged() { emitSignal(&QQuickPathQuad::controlYChanged); }
    void relativeControlXChanged() { emitSignal(&QQuickPathQuad::relativeControlXChanged); }
    void relativeControlYChanged() { emitSignal(&QQuickPathQuad::relativeControlYChanged); }

private:
    qreal m_controlX = 0;
    qreal m_controlY = 0;
    qreal m_relativeControlX = std::numeric_limits<qreal>::quiet_NaN();
    qreal m_relativeControlY = std::numeric_limits<qreal>::quiet_NaN();
    bool m_controlXSet = false;
    bool m_controlYSet = false;
};

class QQuickPathCubic : public QQuickCurve {
    Q_OBJECT
    Q_PROPERTY(qreal control1X READ control1X WRITE setControl1X NOTIFY control1XChanged)
    Q_PROPERTY(qreal control1Y READ control1Y WRITE setControl1Y NOTIFY control1YChanged)
    Q_PROPERTY(qreal control2X READ control2X WRITE setControl2X NOTIFY control2XChanged)
    Q_PROPERTY(qreal control2Y READ control2Y WRITE setControl2Y NOTIFY control2YChanged)
    Q_PROPERTY(
        qreal relativeControl1X READ relativeControl1X WRITE setRelativeControl1X NOTIFY relativeControl1XChanged)
    Q_PROPERTY(
        qreal relativeControl1Y READ relativeControl1Y WRITE setRelativeControl1Y NOTIFY relativeControl1YChanged)
    Q_PROPERTY(
        qreal relativeControl2X READ relativeControl2X WRITE setRelativeControl2X NOTIFY relativeControl2XChanged)
    Q_PROPERTY(
        qreal relativeControl2Y READ relativeControl2Y WRITE setRelativeControl2Y NOTIFY relativeControl2YChanged)

public:
    explicit QQuickPathCubic(QObject *parent = nullptr);
    ~QQuickPathCubic() override;
    qreal control1X() const { return m_c[0]; }
    void setControl1X(qreal v) { set(0, v); }
    qreal control1Y() const { return m_c[1]; }
    void setControl1Y(qreal v) { set(1, v); }
    qreal control2X() const { return m_c[2]; }
    void setControl2X(qreal v) { set(2, v); }
    qreal control2Y() const { return m_c[3]; }
    void setControl2Y(qreal v) { set(3, v); }
    qreal relativeControl1X() const { return m_r[0]; }
    void setRelativeControl1X(qreal v) { setRelative(0, v); }
    qreal relativeControl1Y() const { return m_r[1]; }
    void setRelativeControl1Y(qreal v) { setRelative(1, v); }
    qreal relativeControl2X() const { return m_r[2]; }
    void setRelativeControl2X(qreal v) { setRelative(2, v); }
    qreal relativeControl2Y() const { return m_r[3]; }
    void setRelativeControl2Y(qreal v) { setRelative(3, v); }
    void addToPath(QPainterPath *path, QQuickPathContext *context) override;

signals:
    void control1XChanged() { emitSignal(&QQuickPathCubic::control1XChanged); }
    void control1YChanged() { emitSignal(&QQuickPathCubic::control1YChanged); }
    void control2XChanged() { emitSignal(&QQuickPathCubic::control2XChanged); }
    void control2YChanged() { emitSignal(&QQuickPathCubic::control2YChanged); }
    void relativeControl1XChanged() { emitSignal(&QQuickPathCubic::relativeControl1XChanged); }
    void relativeControl1YChanged() { emitSignal(&QQuickPathCubic::relativeControl1YChanged); }
    void relativeControl2XChanged() { emitSignal(&QQuickPathCubic::relativeControl2XChanged); }
    void relativeControl2YChanged() { emitSignal(&QQuickPathCubic::relativeControl2YChanged); }

private:
    void set(int index, qreal value);
    void setRelative(int index, qreal value);
    void notify(int index, bool relative);
    qreal m_c[4] = {0, 0, 0, 0};
    bool m_set[4] = {false, false, false, false};
    qreal m_r[4] = {std::numeric_limits<qreal>::quiet_NaN(), std::numeric_limits<qreal>::quiet_NaN(),
                    std::numeric_limits<qreal>::quiet_NaN(), std::numeric_limits<qreal>::quiet_NaN()};
};

class QQuickPathArc : public QQuickCurve {
    Q_OBJECT
    Q_PROPERTY(qreal radiusX READ radiusX WRITE setRadiusX NOTIFY radiusXChanged)
    Q_PROPERTY(qreal radiusY READ radiusY WRITE setRadiusY NOTIFY radiusYChanged)
    Q_PROPERTY(bool useLargeArc READ useLargeArc WRITE setUseLargeArc NOTIFY useLargeArcChanged)
    Q_PROPERTY(ArcDirection direction READ direction WRITE setDirection NOTIFY directionChanged)
    Q_PROPERTY(qreal xAxisRotation READ xAxisRotation WRITE setXAxisRotation NOTIFY xAxisRotationChanged)

public:
    enum ArcDirection { Clockwise, Counterclockwise };
    Q_ENUM(ArcDirection)

    explicit QQuickPathArc(QObject *parent = nullptr);
    ~QQuickPathArc() override;
    qreal radiusX() const { return m_radiusX; }
    void setRadiusX(qreal radius);
    qreal radiusY() const { return m_radiusY; }
    void setRadiusY(qreal radius);
    bool useLargeArc() const { return m_largeArc; }
    void setUseLargeArc(bool large);
    ArcDirection direction() const { return m_direction; }
    void setDirection(ArcDirection direction);
    qreal xAxisRotation() const { return m_rotation; }
    void setXAxisRotation(qreal rotation);
    void addToPath(QPainterPath *path, QQuickPathContext *context) override;

signals:
    void radiusXChanged() { emitSignal(&QQuickPathArc::radiusXChanged); }
    void radiusYChanged() { emitSignal(&QQuickPathArc::radiusYChanged); }
    void useLargeArcChanged() { emitSignal(&QQuickPathArc::useLargeArcChanged); }
    void directionChanged() { emitSignal(&QQuickPathArc::directionChanged); }
    void xAxisRotationChanged() { emitSignal(&QQuickPathArc::xAxisRotationChanged); }

private:
    qreal m_radiusX = 0;
    qreal m_radiusY = 0;
    bool m_largeArc = false;
    ArcDirection m_direction = Clockwise;
    qreal m_rotation = 0;
};

class QQuickPathAngleArc : public QQuickPathElement {
    Q_OBJECT
    Q_PROPERTY(qreal centerX READ centerX WRITE setCenterX NOTIFY centerXChanged)
    Q_PROPERTY(qreal centerY READ centerY WRITE setCenterY NOTIFY centerYChanged)
    Q_PROPERTY(qreal radiusX READ radiusX WRITE setRadiusX NOTIFY radiusXChanged)
    Q_PROPERTY(qreal radiusY READ radiusY WRITE setRadiusY NOTIFY radiusYChanged)
    Q_PROPERTY(qreal startAngle READ startAngle WRITE setStartAngle NOTIFY startAngleChanged)
    Q_PROPERTY(qreal sweepAngle READ sweepAngle WRITE setSweepAngle NOTIFY sweepAngleChanged)
    Q_PROPERTY(bool moveToStart READ moveToStart WRITE setMoveToStart NOTIFY moveToStartChanged)

public:
    explicit QQuickPathAngleArc(QObject *parent = nullptr);
    ~QQuickPathAngleArc() override;
    qreal centerX() const { return m_centerX; }
    void setCenterX(qreal v);
    qreal centerY() const { return m_centerY; }
    void setCenterY(qreal v);
    qreal radiusX() const { return m_radiusX; }
    void setRadiusX(qreal v);
    qreal radiusY() const { return m_radiusY; }
    void setRadiusY(qreal v);
    qreal startAngle() const { return m_startAngle; }
    void setStartAngle(qreal v);
    qreal sweepAngle() const { return m_sweepAngle; }
    void setSweepAngle(qreal v);
    bool moveToStart() const { return m_moveToStart; }
    void setMoveToStart(bool move);
    void addToPath(QPainterPath *path, QQuickPathContext *context) override;

signals:
    void centerXChanged() { emitSignal(&QQuickPathAngleArc::centerXChanged); }
    void centerYChanged() { emitSignal(&QQuickPathAngleArc::centerYChanged); }
    void radiusXChanged() { emitSignal(&QQuickPathAngleArc::radiusXChanged); }
    void radiusYChanged() { emitSignal(&QQuickPathAngleArc::radiusYChanged); }
    void startAngleChanged() { emitSignal(&QQuickPathAngleArc::startAngleChanged); }
    void sweepAngleChanged() { emitSignal(&QQuickPathAngleArc::sweepAngleChanged); }
    void moveToStartChanged() { emitSignal(&QQuickPathAngleArc::moveToStartChanged); }

private:
    qreal m_centerX = 0;
    qreal m_centerY = 0;
    qreal m_radiusX = 0;
    qreal m_radiusY = 0;
    qreal m_startAngle = 0;
    qreal m_sweepAngle = 0;
    bool m_moveToStart = true;
};

// A Catmull-Rom spline through the points of consecutive PathCurve elements.
class QQuickPathCatmullRomCurve : public QQuickCurve {
    Q_OBJECT

public:
    explicit QQuickPathCatmullRomCurve(QObject *parent = nullptr);
    ~QQuickPathCatmullRomCurve() override;
    void addToPath(QPainterPath *path, QQuickPathContext *context) override;
};

class QQuickPathSvg : public QQuickPathElement {
    Q_OBJECT
    Q_PROPERTY(QString path READ path WRITE setPath NOTIFY pathChanged)

public:
    explicit QQuickPathSvg(QObject *parent = nullptr);
    ~QQuickPathSvg() override;
    QString path() const { return m_path; }
    void setPath(const QString &path);
    void addToPath(QPainterPath *path, QQuickPathContext *context) override;

signals:
    void pathChanged() { emitSignal(&QQuickPathSvg::pathChanged); }

private:
    QString m_path;
};

class QQuickPathPolyline : public QQuickPathElement {
    Q_OBJECT
    Q_PROPERTY(QVariant path READ path WRITE setPath NOTIFY pathChanged)
    Q_PROPERTY(QPointF start READ start NOTIFY startChanged)

public:
    explicit QQuickPathPolyline(QObject *parent = nullptr);
    ~QQuickPathPolyline() override;
    QVariant path() const { return m_value; }
    void setPath(const QVariant &path);
    QPointF start() const { return m_points.isEmpty() ? QPointF() : m_points.first(); }
    void addToPath(QPainterPath *path, QQuickPathContext *context) override;

signals:
    void pathChanged() { emitSignal(&QQuickPathPolyline::pathChanged); }
    void startChanged() { emitSignal(&QQuickPathPolyline::startChanged); }

private:
    QVariant m_value;
    QList<QPointF> m_points;
};

class QQuickPathMultiline : public QQuickPathElement {
    Q_OBJECT
    Q_PROPERTY(QVariant paths READ paths WRITE setPaths NOTIFY pathsChanged)
    Q_PROPERTY(QPointF start READ start NOTIFY startChanged)

public:
    explicit QQuickPathMultiline(QObject *parent = nullptr);
    ~QQuickPathMultiline() override;
    QVariant paths() const { return m_value; }
    void setPaths(const QVariant &paths);
    QPointF start() const;
    void addToPath(QPainterPath *path, QQuickPathContext *context) override;

signals:
    void pathsChanged() { emitSignal(&QQuickPathMultiline::pathsChanged); }
    void startChanged() { emitSignal(&QQuickPathMultiline::startChanged); }

private:
    QVariant m_value;
    QList<QList<QPointF>> m_lines;
};

class QQuickPathRectangle : public QQuickPathElement {
    Q_OBJECT
    Q_PROPERTY(qreal x READ x WRITE setX NOTIFY xChanged)
    Q_PROPERTY(qreal y READ y WRITE setY NOTIFY yChanged)
    Q_PROPERTY(qreal width READ width WRITE setWidth NOTIFY widthChanged)
    Q_PROPERTY(qreal height READ height WRITE setHeight NOTIFY heightChanged)
    Q_PROPERTY(qreal strokeAdjustment READ strokeAdjustment WRITE setStrokeAdjustment NOTIFY strokeAdjustmentChanged)
    Q_PROPERTY(qreal radius READ radius WRITE setRadius NOTIFY radiusChanged)
    Q_PROPERTY(qreal topLeftRadius READ topLeftRadius WRITE setTopLeftRadius RESET resetTopLeftRadius NOTIFY
                   topLeftRadiusChanged)
    Q_PROPERTY(qreal topRightRadius READ topRightRadius WRITE setTopRightRadius RESET resetTopRightRadius NOTIFY
                   topRightRadiusChanged)
    Q_PROPERTY(qreal bottomLeftRadius READ bottomLeftRadius WRITE setBottomLeftRadius RESET resetBottomLeftRadius NOTIFY
                   bottomLeftRadiusChanged)
    Q_PROPERTY(qreal bottomRightRadius READ bottomRightRadius WRITE setBottomRightRadius RESET resetBottomRightRadius
                   NOTIFY bottomRightRadiusChanged)
    Q_PROPERTY(bool bevel READ bevel WRITE setBevel NOTIFY bevelChanged)

public:
    explicit QQuickPathRectangle(QObject *parent = nullptr);
    ~QQuickPathRectangle() override;
    qreal x() const { return m_rect.x(); }
    void setX(qreal x);
    qreal y() const { return m_rect.y(); }
    void setY(qreal y);
    qreal width() const { return m_rect.width(); }
    void setWidth(qreal width);
    qreal height() const { return m_rect.height(); }
    void setHeight(qreal height);
    qreal strokeAdjustment() const { return m_strokeAdjustment; }
    void setStrokeAdjustment(qreal adjustment);
    qreal radius() const { return m_radius; }
    void setRadius(qreal radius);
    qreal topLeftRadius() const { return corner(0); }
    void setTopLeftRadius(qreal r) { setCorner(0, r); }
    void resetTopLeftRadius() { setCorner(0, -1); }
    qreal topRightRadius() const { return corner(1); }
    void setTopRightRadius(qreal r) { setCorner(1, r); }
    void resetTopRightRadius() { setCorner(1, -1); }
    qreal bottomLeftRadius() const { return corner(2); }
    void setBottomLeftRadius(qreal r) { setCorner(2, r); }
    void resetBottomLeftRadius() { setCorner(2, -1); }
    qreal bottomRightRadius() const { return corner(3); }
    void setBottomRightRadius(qreal r) { setCorner(3, r); }
    void resetBottomRightRadius() { setCorner(3, -1); }
    bool bevel() const { return m_bevel; }
    void setBevel(bool bevel);
    void addToPath(QPainterPath *path, QQuickPathContext *context) override;

signals:
    void xChanged() { emitSignal(&QQuickPathRectangle::xChanged); }
    void yChanged() { emitSignal(&QQuickPathRectangle::yChanged); }
    void widthChanged() { emitSignal(&QQuickPathRectangle::widthChanged); }
    void heightChanged() { emitSignal(&QQuickPathRectangle::heightChanged); }
    void strokeAdjustmentChanged() { emitSignal(&QQuickPathRectangle::strokeAdjustmentChanged); }
    void radiusChanged() { emitSignal(&QQuickPathRectangle::radiusChanged); }
    void topLeftRadiusChanged() { emitSignal(&QQuickPathRectangle::topLeftRadiusChanged); }
    void topRightRadiusChanged() { emitSignal(&QQuickPathRectangle::topRightRadiusChanged); }
    void bottomLeftRadiusChanged() { emitSignal(&QQuickPathRectangle::bottomLeftRadiusChanged); }
    void bottomRightRadiusChanged() { emitSignal(&QQuickPathRectangle::bottomRightRadiusChanged); }
    void bevelChanged() { emitSignal(&QQuickPathRectangle::bevelChanged); }

private:
    qreal corner(int index) const;
    void setCorner(int index, qreal radius);
    void notifyCorner(int index);
    QRectF m_rect;
    qreal m_strokeAdjustment = 0;
    qreal m_radius = 0;
    qreal m_corners[4] = {-1, -1, -1, -1};
    bool m_bevel = false;
};

class QQuickPathText : public QQuickPathElement {
    Q_OBJECT
    Q_PROPERTY(qreal x READ x WRITE setX NOTIFY xChanged)
    Q_PROPERTY(qreal y READ y WRITE setY NOTIFY yChanged)
    Q_PROPERTY(qreal width READ width NOTIFY textChanged)
    Q_PROPERTY(qreal height READ height NOTIFY textChanged)
    Q_PROPERTY(QString text READ text WRITE setText NOTIFY textChanged)
    Q_PROPERTY(QFont font READ font WRITE setFont NOTIFY fontChanged)

public:
    explicit QQuickPathText(QObject *parent = nullptr);
    ~QQuickPathText() override;
    qreal x() const { return m_x; }
    void setX(qreal x);
    qreal y() const { return m_y; }
    void setY(qreal y);
    qreal width() const;
    qreal height() const;
    QString text() const { return m_text; }
    void setText(const QString &text);
    QFont font() const { return m_font; }
    void setFont(const QFont &font);
    void addToPath(QPainterPath *path, QQuickPathContext *context) override;

signals:
    void xChanged() { emitSignal(&QQuickPathText::xChanged); }
    void yChanged() { emitSignal(&QQuickPathText::yChanged); }
    void textChanged() { emitSignal(&QQuickPathText::textChanged); }
    void fontChanged() { emitSignal(&QQuickPathText::fontChanged); }

private:
    qreal m_x = 0;
    qreal m_y = 0;
    QString m_text;
    QFont m_font;
};

class QQuickPath : public QObject {
    Q_OBJECT
    Q_PROPERTY(QQmlListProperty<QQuickPathElement> pathElements READ pathElements)
    Q_PROPERTY(qreal startX READ startX WRITE setStartX RESET resetStartX NOTIFY startXChanged)
    Q_PROPERTY(qreal startY READ startY WRITE setStartY RESET resetStartY NOTIFY startYChanged)
    Q_PROPERTY(bool closed READ isClosed NOTIFY changed)
    Q_PROPERTY(bool simplify READ simplify WRITE setSimplify NOTIFY simplifyChanged)
    Q_PROPERTY(QSizeF scale READ scale WRITE setScale NOTIFY scaleChanged)
    Q_PROPERTY(bool asynchronous READ asynchronous WRITE setAsynchronous NOTIFY asynchronousChanged)
    Q_CLASSINFO("DefaultProperty", "pathElements")

public:
    explicit QQuickPath(QObject *parent = nullptr);
    ~QQuickPath() override;

    QQmlListProperty<QQuickPathElement> pathElements();
    const QList<QQuickPathElement *> &elements() const { return m_elements; }
    void appendElement(QQuickPathElement *element);
    void clearElements();

    qreal startX() const;
    void setStartX(qreal x);
    void resetStartX();
    qreal startY() const;
    void setStartY(qreal y);
    void resetStartY();
    bool isClosed() const;
    bool simplify() const { return m_simplify; }
    void setSimplify(bool simplify);
    QSizeF scale() const { return m_scale; }
    void setScale(const QSizeF &scale);
    bool asynchronous() const { return m_asynchronous; }
    void setAsynchronous(bool asynchronous);

    // The path the elements describe, scaled by scale.
    QPainterPath path() const;

    Q_INVOKABLE QPointF pointAtPercent(qreal t) const;

    // For each element, how far along the path it ends, from 0 to 1 of the path's length; an element that does not
    // draw, such as PathAttribute, is where the elements before it end. PathView places its attributes this way.
    QList<qreal> elementPercents() const;

signals:
    void changed() { emitSignal(&QQuickPath::changed); }
    void startXChanged() { emitSignal(&QQuickPath::startXChanged); }
    void startYChanged() { emitSignal(&QQuickPath::startYChanged); }
    void simplifyChanged() { emitSignal(&QQuickPath::simplifyChanged); }
    void scaleChanged() { emitSignal(&QQuickPath::scaleChanged); }
    void asynchronousChanged() { emitSignal(&QQuickPath::asynchronousChanged); }

protected:
    // Called whenever the path changes, before changed() is emitted.
    virtual void pathChanged() {}

private:
    void elementChanged();
    void invalidate();
    // Builds the path; if `lengths` is given, fills it with the length of the path after each element.
    QPainterPath buildPath(QList<qreal> *lengths) const;

    QList<QQuickPathElement *> m_elements;
    qreal m_startX = std::numeric_limits<qreal>::quiet_NaN();
    qreal m_startY = std::numeric_limits<qreal>::quiet_NaN();
    bool m_simplify = false;
    bool m_asynchronous = false;
    QSizeF m_scale = QSizeF(1, 1);
    mutable QPainterPath m_cache;
    mutable bool m_cacheValid = false;
};
