// MIT License - see LICENSE
#include "qgeovaluetypes_p.h"

#include "qqmlengine_p.h"

#include <QtCore/qhash.h>
#include <QtCore/qmutex.h>
#include <QtCore/qnumeric.h>
#include <QtPositioning/qgeocircle.h>
#include <QtPositioning/qgeopath.h>
#include <QtPositioning/qgeopolygon.h>
#include <QtPositioning/qgeorectangle.h>
#include <QtPositioning/qgeosatelliteinfo.h>
#include <QtPositioning/qgeoshape.h>

#include <deque>
#include <map>
#include <utility>

namespace QtPositioningQuickPrivate {

using QtJSPrivate::Function;
using QtJSPrivate::Object;

namespace {

struct ListConverter {
    QMetaType element;
    std::function<QVariantList(const QVariant &)> split;
    std::function<QVariant(const QVariantList &)> join;
};

struct Registry {
    QMutex mutex;
    std::deque<ValueType> types; // a deque, so that pointers to its entries stay valid
    QHash<int, const ValueType *> byType;
    std::map<std::pair<int, int>, std::function<bool(const QVariant &, QVariant *)>> conversions;
    QHash<int, ListConverter> lists;
};

Registry &registry() {
    static Registry r;
    return r;
}

const ValueType *typeOf(QMetaType type) {
    Registry &r = registry();
    const QMutexLocker locker(&r.mutex);
    return r.byType.value(type.id(), nullptr);
}

bool convert(const QVariant &in, QMetaType target, QVariant *out) {
    std::function<bool(const QVariant &, QVariant *)> fn;
    {
        Registry &r = registry();
        const QMutexLocker locker(&r.mutex);
        const auto it = r.conversions.find({in.metaType().id(), target.id()});
        if (it == r.conversions.end())
            return false;
        fn = it->second;
    }
    return fn(in, out);
}

bool listOf(QMetaType type, ListConverter *out) {
    Registry &r = registry();
    const QMutexLocker locker(&r.mutex);
    const auto it = r.lists.constFind(type.id());
    if (it == r.lists.constEnd())
        return false;
    *out = *it;
    return true;
}

// A value of a registered type as scripts see it: an object whose fields and methods are those of its type, and
// which carries the C++ value, kept up to date as the script changes it.
class GeoValue : public Object {
public:
    GeoValue(Object *prototype, const ValueType *valueType, const QVariant &value)
        : Object(prototype, Class::Host), type(valueType) {
        variant = value;
    }

    const ValueType *type;

    bool getOwn(Runtime &rt, const QString &key, const Value &receiver, Value *out) override {
        if (const ValueField *f = type->field(key)) {
            *out = f->get(rt, variant);
            return true;
        }
        if (const ValueMethod *m = type->method(key)) {
            *out = Value::object(methodFunction(rt, m));
            return true;
        }
        return Object::getOwn(rt, key, receiver, out);
    }

    bool setOwn(Runtime &rt, const QString &key, const Value &value, const Value &receiver) override {
        if (const ValueField *f = type->field(key)) {
            if (f->set)
                f->set(rt, variant, value);
            return true; // a field that scripts only read keeps its value, as in Qt
        }
        if (type->method(key))
            return true;
        return Object::setOwn(rt, key, value, receiver);
    }

    bool hasOwn(Runtime &rt, const QString &key) override {
        return type->field(key) || type->method(key) || Object::hasOwn(rt, key);
    }

    QStringList enumerableKeys(Runtime &rt) override {
        QStringList keys;
        for (const ValueField &f : type->fields)
            keys.append(f.name);
        keys.append(Object::enumerableKeys(rt));
        return keys;
    }

private:
    static Function *methodFunction(Runtime &runtime, const ValueMethod *m) {
        return runtime.newNative(m->name, m->length, [m](Runtime &rt, const Value &self, const Values &args, Object *) {
            auto *value = self.isObject() ? dynamic_cast<GeoValue *>(self.asObject()) : nullptr;
            if (!value)
                rt.throwTypeError(
                    QStringLiteral("%1() called on something that is not a value of its type").arg(m->name));
            return m->call(rt, value->variant, args);
        });
    }
};

// The concrete shape that a geoShape holds: a geoRectangle, geoCircle, geoPath or geoPolygon.
QVariant concreteShape(const QGeoShape &shape) {
    switch (shape.type()) {
    case QGeoShape::RectangleType:
        return QVariant::fromValue(QGeoRectangle(shape));
    case QGeoShape::CircleType:
        return QVariant::fromValue(QGeoCircle(shape));
    case QGeoShape::PathType:
        return QVariant::fromValue(QGeoPath(shape));
    case QGeoShape::PolygonType:
        return QVariant::fromValue(QGeoPolygon(shape));
    default:
        return QVariant::fromValue(shape);
    }
}

bool fromVariant(Runtime &rt, const QVariant &variant, Value *out) {
    QVariant v = variant;
    if (v.metaType() == QMetaType::fromType<QGeoShape>())
        v = concreteShape(v.value<QGeoShape>());
    if (const ValueType *type = typeOf(v.metaType())) {
        *out = Value::object(rt.heap.make<GeoValue>(rt.objectProto, type, v));
        return true;
    }
    ListConverter list;
    if (listOf(v.metaType(), &list)) {
        Values items;
        for (const QVariant &item : list.split(v))
            items.push_back(rt.fromVariant(item));
        *out = Value::object(rt.newArray(items));
        return true;
    }
    return false;
}

double numberField(Runtime &rt, Object *o, const char *name, bool *present) {
    const QString key = QString::fromLatin1(name);
    *present = rt.has(o, key);
    return *present ? rt.toNumber(rt.getFromObject(o, key, Value::object(o))) : qQNaN();
}

bool toVariant(Runtime &rt, const Value &value, QMetaType target, QVariant *out) {
    if (!value.isObject())
        return false;
    Object *o = value.asObject();
    if (auto *geo = dynamic_cast<GeoValue *>(o)) {
        if (geo->variant.metaType() == target) {
            *out = geo->variant;
            return true;
        }
        return convert(geo->variant, target, out);
    }
    ListConverter list;
    if (listOf(target, &list) && (o->cls == Object::Class::Array || o->cls == Object::Class::Arguments)) {
        QVariantList items;
        for (const Value &e : o->elements)
            items.append(rt.toVariant(e, list.element));
        *out = list.join(items);
        return true;
    }
    // A plain object with a latitude and a longitude, as Qt takes for a coordinate.
    if (target == QMetaType::fromType<QGeoCoordinate>() && o->cls == Object::Class::Object) {
        bool hasLatitude = false, hasLongitude = false, hasAltitude = false;
        const double latitude = numberField(rt, o, "latitude", &hasLatitude);
        const double longitude = numberField(rt, o, "longitude", &hasLongitude);
        const double altitude = numberField(rt, o, "altitude", &hasAltitude);
        if (!hasLatitude || !hasLongitude)
            return false;
        *out = QVariant::fromValue(hasAltitude && !qIsNaN(altitude) ? QGeoCoordinate(latitude, longitude, altitude)
                                                                    : QGeoCoordinate(latitude, longitude));
        return true;
    }
    return false;
}

// The shape a script hands over, as a concrete shape of type T (an empty one if it is not of that type).
template <typename T> T shapeArgument(Runtime &rt, const Values &args, std::size_t index) {
    return T(argument<QGeoShape>(rt, args, index));
}

double numberArgument(Runtime &rt, const Values &args, std::size_t index, double fallback = 0.0) {
    return index < args.size() && !args[index].isUndefined() ? rt.toNumber(args[index]) : fallback;
}

QList<QGeoCoordinate> coordinatesOf(Runtime &rt, const Value &value) {
    return rt.toVariant(value, QMetaType::fromType<QList<QGeoCoordinate>>()).value<QList<QGeoCoordinate>>();
}

// The fields and methods that every shape has.
template <typename T> void addShapeMembers(ValueType &t) {
    t.fields.push_back(getter<T>("type", [](const T &s) { return static_cast<int>(s.type()); }));
    t.fields.push_back(getter<T>("isValid", [](const T &s) { return s.isValid(); }));
    t.fields.push_back(getter<T>("isEmpty", [](const T &s) { return s.isEmpty(); }));
    t.methods.push_back(method<T>("contains", 1, [](Runtime &rt, T &s, const Values &args) {
        return Value::boolean(s.contains(argument<QGeoCoordinate>(rt, args, 0)));
    }));
    t.methods.push_back(method<T>("boundingGeoRectangle", 0, [](Runtime &rt, T &s, const Values &) {
        return rt.fromVariant(QVariant::fromValue(s.boundingGeoRectangle()));
    }));
    t.methods.push_back(
        method<T>("toString", 0, [](Runtime &, T &s, const Values &) { return Value::string(s.toString()); }));
}

// The methods of a list of coordinates: geoPath and geoPolygon.
template <typename T> void addPathMembers(ValueType &t) {
    t.methods.push_back(method<T>("translate", 2, [](Runtime &rt, T &s, const Values &args) {
        s.translate(numberArgument(rt, args, 0), numberArgument(rt, args, 1));
        return Value();
    }));
    t.methods.push_back(method<T>("translated", 2, [](Runtime &rt, T &s, const Values &args) {
        return rt.fromVariant(
            QVariant::fromValue(s.translated(numberArgument(rt, args, 0), numberArgument(rt, args, 1))));
    }));
    t.methods.push_back(method<T>("length", 2, [](Runtime &rt, T &s, const Values &args) {
        return Value::number(s.length(static_cast<qsizetype>(numberArgument(rt, args, 0, 0)),
                                      static_cast<qsizetype>(numberArgument(rt, args, 1, -1))));
    }));
    t.methods.push_back(method<T>(
        "size", 0, [](Runtime &, T &s, const Values &) { return Value::number(static_cast<double>(s.size())); }));
    t.methods.push_back(method<T>("addCoordinate", 1, [](Runtime &rt, T &s, const Values &args) {
        s.addCoordinate(argument<QGeoCoordinate>(rt, args, 0));
        return Value();
    }));
    t.methods.push_back(method<T>("insertCoordinate", 2, [](Runtime &rt, T &s, const Values &args) {
        s.insertCoordinate(static_cast<qsizetype>(numberArgument(rt, args, 0)), argument<QGeoCoordinate>(rt, args, 1));
        return Value();
    }));
    t.methods.push_back(method<T>("replaceCoordinate", 2, [](Runtime &rt, T &s, const Values &args) {
        s.replaceCoordinate(static_cast<qsizetype>(numberArgument(rt, args, 0)), argument<QGeoCoordinate>(rt, args, 1));
        return Value();
    }));
    t.methods.push_back(method<T>("coordinateAt", 1, [](Runtime &rt, T &s, const Values &args) {
        return rt.fromVariant(QVariant::fromValue(s.coordinateAt(static_cast<qsizetype>(numberArgument(rt, args, 0)))));
    }));
    t.methods.push_back(method<T>("containsCoordinate", 1, [](Runtime &rt, T &s, const Values &args) {
        return Value::boolean(s.containsCoordinate(argument<QGeoCoordinate>(rt, args, 0)));
    }));
    // removeCoordinate(coordinate) or removeCoordinate(index).
    t.methods.push_back(method<T>("removeCoordinate", 1, [](Runtime &rt, T &s, const Values &args) {
        if (!args.empty() && args[0].isNumber())
            s.removeCoordinate(static_cast<qsizetype>(args[0].asNumber()));
        else
            s.removeCoordinate(argument<QGeoCoordinate>(rt, args, 0));
        return Value();
    }));
}

} // namespace

const ValueField *ValueType::field(const QString &key) const {
    for (const ValueField &f : fields)
        if (f.name == key)
            return &f;
    return nullptr;
}

const ValueMethod *ValueType::method(const QString &key) const {
    for (const ValueMethod &m : methods)
        if (m.name == key)
            return &m;
    return nullptr;
}

void registerValueType(ValueType type) {
    const ValueType *added = nullptr;
    {
        Registry &r = registry();
        const QMutexLocker locker(&r.mutex);
        if (r.byType.contains(type.type.id()))
            return;
        r.types.push_back(std::move(type));
        added = &r.types.back();
        r.byType.insert(added->type.id(), added);
    }
    // "center.latitude: -27.5" in a document writes the field of the value that the property holds.
    QtQmlPrivate::registerValueTypeWriter(added->type.id(),
                                          [added](Runtime *rt, QVariant *value, const QString &name, const Value &v) {
                                              const ValueField *f = added->field(name);
                                              if (!f || !f->set)
                                                  return false;
                                              if (value->metaType() != added->type)
                                                  *value = QVariant(added->type);
                                              f->set(*rt, *value, v);
                                              return true;
                                          });
}

void registerConversion(QMetaType from, QMetaType to, std::function<bool(const QVariant &in, QVariant *out)> convert) {
    Registry &r = registry();
    const QMutexLocker locker(&r.mutex);
    r.conversions[{from.id(), to.id()}] = std::move(convert);
}

void registerListConverter(QMetaType listType, QMetaType elementType,
                           std::function<QVariantList(const QVariant &list)> split,
                           std::function<QVariant(const QVariantList &items)> join) {
    Registry &r = registry();
    const QMutexLocker locker(&r.mutex);
    r.lists.insert(listType.id(), ListConverter{elementType, std::move(split), std::move(join)});
}

void installValueHooks(Runtime *rt) {
    auto previousFrom = rt->fromVariantHook;
    rt->fromVariantHook = [rt, previousFrom](const QVariant &variant, Value *out) {
        if (fromVariant(*rt, variant, out))
            return true;
        return previousFrom ? previousFrom(variant, out) : false;
    };
    auto previousTo = rt->toVariantHook;
    rt->toVariantHook = [rt, previousTo](const Value &value, QMetaType target, QVariant *out) {
        if (toVariant(*rt, value, target, out))
            return true;
        return previousTo ? previousTo(value, target, out) : false;
    };
}

namespace {

// Every shape converts to geoShape, and a geoShape to the concrete shape it holds.
template <typename T> void registerShapeConversions() {
    registerConversion(QMetaType::fromType<T>(), QMetaType::fromType<QGeoShape>(),
                       [](const QVariant &in, QVariant *out) {
                           *out = QVariant::fromValue(QGeoShape(in.value<T>()));
                           return true;
                       });
    registerConversion(QMetaType::fromType<QGeoShape>(), QMetaType::fromType<T>(),
                       [](const QVariant &in, QVariant *out) {
                           const QGeoShape shape = in.value<QGeoShape>();
                           *out = QVariant::fromValue(T(shape));
                           return true;
                       });
}

ValueType coordinateType() {
    using C = QGeoCoordinate;
    ValueType t;
    t.type = QMetaType::fromType<C>();
    t.name = QStringLiteral("coordinate");
    t.fields.push_back(readWrite("latitude", &C::latitude, &C::setLatitude));
    t.fields.push_back(readWrite("longitude", &C::longitude, &C::setLongitude));
    t.fields.push_back(readWrite("altitude", &C::altitude, &C::setAltitude));
    t.fields.push_back(readOnly("isValid", &C::isValid));
    t.methods.push_back(method<C>("distanceTo", 1, [](Runtime &rt, C &c, const Values &args) {
        return Value::number(c.distanceTo(argument<C>(rt, args, 0)));
    }));
    t.methods.push_back(method<C>("azimuthTo", 1, [](Runtime &rt, C &c, const Values &args) {
        return Value::number(c.azimuthTo(argument<C>(rt, args, 0)));
    }));
    t.methods.push_back(method<C>("atDistanceAndAzimuth", 3, [](Runtime &rt, C &c, const Values &args) {
        return rt.fromVariant(QVariant::fromValue(c.atDistanceAndAzimuth(
            numberArgument(rt, args, 0), numberArgument(rt, args, 1), numberArgument(rt, args, 2))));
    }));
    t.methods.push_back(method<C>("toString", 1, [](Runtime &rt, C &c, const Values &args) {
        const int format = static_cast<int>(numberArgument(rt, args, 0, C::DegreesMinutesSecondsWithHemisphere));
        return Value::string(c.toString(static_cast<C::CoordinateFormat>(qBound(0, format, 5))));
    }));
    return t;
}

ValueType shapeType() {
    ValueType t;
    t.type = QMetaType::fromType<QGeoShape>();
    t.name = QStringLiteral("geoShape");
    addShapeMembers<QGeoShape>(t);
    t.fields.push_back(getter<QGeoShape>("center", [](const QGeoShape &s) { return s.center(); }));
    return t;
}

ValueType rectangleType() {
    using R = QGeoRectangle;
    ValueType t;
    t.type = QMetaType::fromType<R>();
    t.name = QStringLiteral("geoRectangle");
    addShapeMembers<R>(t);
    t.fields.push_back(readWrite("topLeft", &R::topLeft, &R::setTopLeft));
    t.fields.push_back(readWrite("topRight", &R::topRight, &R::setTopRight));
    t.fields.push_back(readWrite("bottomLeft", &R::bottomLeft, &R::setBottomLeft));
    t.fields.push_back(readWrite("bottomRight", &R::bottomRight, &R::setBottomRight));
    t.fields.push_back(readWrite("center", &R::center, &R::setCenter));
    t.fields.push_back(readWrite("width", &R::width, &R::setWidth));
    t.fields.push_back(readWrite("height", &R::height, &R::setHeight));
    t.methods.push_back(method<R>("intersects", 1, [](Runtime &rt, R &r, const Values &args) {
        return Value::boolean(r.intersects(shapeArgument<R>(rt, args, 0)));
    }));
    t.methods.push_back(method<R>("translate", 2, [](Runtime &rt, R &r, const Values &args) {
        r.translate(numberArgument(rt, args, 0), numberArgument(rt, args, 1));
        return Value();
    }));
    t.methods.push_back(method<R>("translated", 2, [](Runtime &rt, R &r, const Values &args) {
        return rt.fromVariant(
            QVariant::fromValue(r.translated(numberArgument(rt, args, 0), numberArgument(rt, args, 1))));
    }));
    t.methods.push_back(method<R>("extendRectangle", 1, [](Runtime &rt, R &r, const Values &args) {
        r.extendRectangle(argument<QGeoCoordinate>(rt, args, 0));
        return Value();
    }));
    t.methods.push_back(method<R>("united", 1, [](Runtime &rt, R &r, const Values &args) {
        return rt.fromVariant(QVariant::fromValue(r.united(shapeArgument<R>(rt, args, 0))));
    }));
    return t;
}

ValueType circleType() {
    using C = QGeoCircle;
    ValueType t;
    t.type = QMetaType::fromType<C>();
    t.name = QStringLiteral("geoCircle");
    addShapeMembers<C>(t);
    t.fields.push_back(readWrite("center", &C::center, &C::setCenter));
    t.fields.push_back(readWrite("radius", &C::radius, &C::setRadius));
    t.methods.push_back(method<C>("translate", 2, [](Runtime &rt, C &c, const Values &args) {
        c.translate(numberArgument(rt, args, 0), numberArgument(rt, args, 1));
        return Value();
    }));
    t.methods.push_back(method<C>("translated", 2, [](Runtime &rt, C &c, const Values &args) {
        return rt.fromVariant(
            QVariant::fromValue(c.translated(numberArgument(rt, args, 0), numberArgument(rt, args, 1))));
    }));
    t.methods.push_back(method<C>("extendCircle", 1, [](Runtime &rt, C &c, const Values &args) {
        c.extendCircle(argument<QGeoCoordinate>(rt, args, 0));
        return Value();
    }));
    return t;
}

ValueType pathType() {
    using P = QGeoPath;
    ValueType t;
    t.type = QMetaType::fromType<P>();
    t.name = QStringLiteral("geoPath");
    addShapeMembers<P>(t);
    t.fields.push_back(accessor<P>(
        "path", [](const P &p) { return p.path(); },
        [](P &p, Runtime &rt, const Value &v) { p.setPath(coordinatesOf(rt, v)); }));
    t.fields.push_back(accessor<P>(
        "width", [](const P &p) { return p.width(); },
        [](P &p, Runtime &rt, const Value &v) { p.setWidth(rt.toNumber(v)); }));
    t.fields.push_back(getter<P>("center", [](const P &p) { return p.center(); }));
    addPathMembers<P>(t);
    t.methods.push_back(method<P>("clearPath", 0, [](Runtime &, P &p, const Values &) {
        p.clearPath();
        return Value();
    }));
    return t;
}

ValueType polygonType() {
    using P = QGeoPolygon;
    ValueType t;
    t.type = QMetaType::fromType<P>();
    t.name = QStringLiteral("geoPolygon");
    addShapeMembers<P>(t);
    t.fields.push_back(accessor<P>(
        "perimeter", [](const P &p) { return p.perimeter(); },
        [](P &p, Runtime &rt, const Value &v) { p.setPerimeter(coordinatesOf(rt, v)); }));
    t.fields.push_back(getter<P>("center", [](const P &p) { return p.center(); }));
    addPathMembers<P>(t);
    t.methods.push_back(method<P>("addHole", 1, [](Runtime &rt, P &p, const Values &args) {
        p.addHole(args.empty() ? QList<QGeoCoordinate>() : coordinatesOf(rt, args[0]));
        return Value();
    }));
    t.methods.push_back(method<P>("hole", 1, [](Runtime &rt, P &p, const Values &args) {
        return rt.fromVariant(QVariant::fromValue(p.holePath(static_cast<qsizetype>(numberArgument(rt, args, 0)))));
    }));
    t.methods.push_back(method<P>("removeHole", 1, [](Runtime &rt, P &p, const Values &args) {
        p.removeHole(static_cast<qsizetype>(numberArgument(rt, args, 0)));
        return Value();
    }));
    t.methods.push_back(method<P>("holesCount", 0, [](Runtime &, P &p, const Values &) {
        return Value::number(static_cast<double>(p.holesCount()));
    }));
    return t;
}

ValueType satelliteType() {
    using S = QGeoSatelliteInfo;
    ValueType t;
    t.type = QMetaType::fromType<S>();
    t.name = QStringLiteral("geoSatelliteInfo");
    t.fields.push_back(getter<S>("satelliteSystem", [](const S &s) { return static_cast<int>(s.satelliteSystem()); }));
    t.fields.push_back(readOnly("satelliteIdentifier", &S::satelliteIdentifier));
    t.fields.push_back(readOnly("signalStrength", &S::signalStrength));
    t.methods.push_back(method<S>("attribute", 1, [](Runtime &rt, S &s, const Values &args) {
        const auto attribute = static_cast<S::Attribute>(static_cast<int>(numberArgument(rt, args, 0)));
        return Value::number(s.hasAttribute(attribute) ? s.attribute(attribute) : -1.0);
    }));
    t.methods.push_back(method<S>("hasAttribute", 1, [](Runtime &rt, S &s, const Values &args) {
        return Value::boolean(s.hasAttribute(static_cast<S::Attribute>(static_cast<int>(numberArgument(rt, args, 0)))));
    }));
    t.methods.push_back(method<S>("toString", 0, [](Runtime &, S &s, const Values &) {
        return Value::string(QStringLiteral("QGeoSatelliteInfo(system %1, id %2, signal %3)")
                                 .arg(static_cast<int>(s.satelliteSystem()))
                                 .arg(s.satelliteIdentifier())
                                 .arg(s.signalStrength()));
    }));
    return t;
}

} // namespace

void registerPositioningValueTypes() {
    registerValueType(coordinateType());
    registerValueType(shapeType());
    registerValueType(rectangleType());
    registerValueType(circleType());
    registerValueType(pathType());
    registerValueType(polygonType());
    registerValueType(satelliteType());
    registerShapeConversions<QGeoRectangle>();
    registerShapeConversions<QGeoCircle>();
    registerShapeConversions<QGeoPath>();
    registerShapeConversions<QGeoPolygon>();
    registerListType<QGeoCoordinate>();
    registerListType<QGeoSatelliteInfo>();
    registerListType<QGeoRectangle>();
    registerListType<QGeoShape>();
}

} // namespace QtPositioningQuickPrivate
