// MIT License - see LICENSE
//
// C++ types for the QML tests: a gauge with properties, a signal and a default list property, and a
// singleton; an attached type, a value source and a type with point and rectangle properties.
#pragma once

#include <QtCore/qobject.h>
#include <QtCore/qpoint.h>
#include <QtCore/qrect.h>
#include <QtCore/qstring.h>
#include <QtQml/qjsengine.h>
#include <QtQml/qqml.h>
#include <QtQml/qqmllist.h>
#include <QtQml/qqmlproperty.h>
#include <QtQml/qqmlpropertyvaluesource.h>

class Gauge : public QObject, public QQmlParserStatus {
    Q_OBJECT
    Q_PROPERTY(double value READ value WRITE setValue NOTIFY valueChanged)
    Q_PROPERTY(QString label READ label WRITE setLabel NOTIFY labelChanged)
    Q_PROPERTY(Gauge *next READ next WRITE setNext NOTIFY nextChanged)
    Q_PROPERTY(QQmlListProperty<QObject> parts READ parts)
    Q_PROPERTY(Unit unit READ unit WRITE setUnit NOTIFY unitChanged)
    Q_CLASSINFO("DefaultProperty", "parts")
public:
    enum Unit { Celsius, Fahrenheit };
    Q_ENUM(Unit)

    explicit Gauge(QObject *parent = nullptr) : QObject(parent) {}

    double value() const { return m_value; }
    void setValue(double v) {
        if (v == m_value)
            return;
        m_value = v;
        emit valueChanged();
    }
    QString label() const { return m_label; }
    void setLabel(const QString &l) {
        if (l == m_label)
            return;
        m_label = l;
        emit labelChanged();
    }
    Gauge *next() const { return m_next; }
    void setNext(Gauge *n) {
        if (n == m_next)
            return;
        m_next = n;
        emit nextChanged();
    }
    QQmlListProperty<QObject> parts() { return QQmlListProperty<QObject>(this, &m_parts); }
    Unit unit() const { return m_unit; }
    void setUnit(Unit u) {
        if (u == m_unit)
            return;
        m_unit = u;
        emit unitChanged();
    }

    Q_INVOKABLE double doubled() const { return m_value * 2; }
    // Describes the variant it is given, so a test can see what a QVariant parameter receives.
    Q_INVOKABLE QString describe(const QVariant &v) const {
        return QString::fromLatin1(v.metaType().name()) + QLatin1Char(':') + v.toString();
    }

    void classBegin() override { ++begun; }
    void componentComplete() override { completedWithValue = m_value; }

    QList<QObject *> m_parts;
    int begun = 0;
    double completedWithValue = -1;

signals:
    void valueChanged() { emitSignal(&Gauge::valueChanged); }
    void labelChanged() { emitSignal(&Gauge::labelChanged); }
    void nextChanged() { emitSignal(&Gauge::nextChanged); }
    void unitChanged() { emitSignal(&Gauge::unitChanged); }
    void alarm(int level, const QString &reason) { emitSignal(&Gauge::alarm, level, reason); }

private:
    double m_value = 0;
    QString m_label;
    Gauge *m_next = nullptr;
    Unit m_unit = Celsius;
};

// A factory whose objects belong to the script that receives them.
class Spawner : public QObject {
    Q_OBJECT
public:
    static inline int alive = 0;
    Q_INVOKABLE QObject *spawn() const {
        auto *o = new QObject;
        ++alive;
        QObject::connect(o, &QObject::destroyed, [] { --alive; });
        return o;
    }
    Q_INVOKABLE QObject *spawnKept() const {
        QObject *o = spawn();
        QJSEngine::setObjectOwnership(o, QJSEngine::CppOwnership);
        return o;
    }
};

class Settings : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString theme READ theme WRITE setTheme NOTIFY themeChanged)
public:
    QString theme() const { return m_theme; }
    void setTheme(const QString &t) {
        if (t == m_theme)
            return;
        m_theme = t;
        emit themeChanged();
    }

signals:
    void themeChanged() { emitSignal(&Settings::themeChanged); }

private:
    QString m_theme = QStringLiteral("light");
};

// Attached properties: "Tag.label" on any object.
class TagAttached : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString label READ label WRITE setLabel NOTIFY labelChanged)
    Q_PROPERTY(int weight READ weight WRITE setWeight NOTIFY weightChanged)
public:
    explicit TagAttached(QObject *parent) : QObject(parent) {}
    QString label() const { return m_label; }
    void setLabel(const QString &l) {
        if (l == m_label)
            return;
        m_label = l;
        emit labelChanged();
    }
    int weight() const { return m_weight; }
    void setWeight(int w) {
        if (w == m_weight)
            return;
        m_weight = w;
        emit weightChanged();
    }

signals:
    void labelChanged() { emitSignal(&TagAttached::labelChanged); }
    void weightChanged() { emitSignal(&TagAttached::weightChanged); }
    void pinged(int times) { emitSignal(&TagAttached::pinged, times); }

private:
    QString m_label;
    int m_weight = 0;
};

class Tag : public QObject {
    Q_OBJECT
public:
    static TagAttached *qmlAttachedProperties(QObject *object) { return new TagAttached(object); }
};

// A value source: "Doubler on value {}" writes twice its factor to the property when complete.
class Doubler : public QObject, public QQmlPropertyValueSource, public QQmlParserStatus {
    Q_OBJECT
    Q_PROPERTY(double factor READ factor WRITE setFactor)
public:
    double factor() const { return m_factor; }
    void setFactor(double f) { m_factor = f; }
    void setTarget(const QQmlProperty &property) override { m_target = property; }
    void classBegin() override {}
    void componentComplete() override { m_target.write(m_factor * 2); }

    QQmlProperty m_target;

private:
    double m_factor = 1;
};

// A point and a rectangle, for writing their fields from QML.
class Shape : public QObject {
    Q_OBJECT
    Q_PROPERTY(QPointF origin READ origin WRITE setOrigin NOTIFY originChanged)
    Q_PROPERTY(QRectF bounds READ bounds WRITE setBounds NOTIFY boundsChanged)
public:
    QPointF origin() const { return m_origin; }
    void setOrigin(const QPointF &p) {
        if (p == m_origin)
            return;
        m_origin = p;
        emit originChanged();
    }
    QRectF bounds() const { return m_bounds; }
    void setBounds(const QRectF &r) {
        if (r == m_bounds)
            return;
        m_bounds = r;
        emit boundsChanged();
    }

signals:
    void originChanged() { emitSignal(&Shape::originChanged); }
    void boundsChanged() { emitSignal(&Shape::boundsChanged); }

private:
    QPointF m_origin;
    QRectF m_bounds;
};
