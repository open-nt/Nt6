// MIT License - see LICENSE
// The vector2d, vector3d, vector4d and quaternion value types of QML: their JavaScript form, Qt.vector3d() and the
// other helpers, and the grouped properties ("position.x: 4") of properties of those types.
#include "qjsbuiltins_p.h"
#include "qjsruntime_p.h"
#include "qqmlengine_p.h"
#include "qquickvaluetypes_p.h"

#include <QtCore/qstringlist.h>
#include <QtGui/qquaternion.h>
#include <QtGui/qvectornd.h>

#include <array>
#include <cmath>

using QtJSPrivate::Object;
using QtJSPrivate::Runtime;
using QtJSPrivate::Value;
using QtJSPrivate::Values;

namespace {

using Components = std::array<float, 4>;

// The fields of each type, in the order of its constructor helper.
const char *const vector2dFields[] = {"x", "y"};
const char *const vector3dFields[] = {"x", "y", "z"};
const char *const vector4dFields[] = {"x", "y", "z", "w"};
const char *const quaternionFields[] = {"scalar", "x", "y", "z"};

struct Kind {
    int typeId;
    int count;
    const char *const *fields;
    const char *typeName;
};

const Kind kinds[] = {{QMetaType::QVector2D, 2, vector2dFields, "QVector2D"},
                      {QMetaType::QVector3D, 3, vector3dFields, "QVector3D"},
                      {QMetaType::QVector4D, 4, vector4dFields, "QVector4D"},
                      {QMetaType::QQuaternion, 4, quaternionFields, "QQuaternion"}};

const Kind *kindOf(int typeId) {
    for (const Kind &k : kinds)
        if (k.typeId == typeId)
            return &k;
    return nullptr;
}

Components componentsOf(const QVariant &v) {
    switch (v.metaType().id()) {
    case QMetaType::QVector2D: {
        const auto p = v.value<QVector2D>();
        return {p.x(), p.y(), 0, 0};
    }
    case QMetaType::QVector3D: {
        const auto p = v.value<QVector3D>();
        return {p.x(), p.y(), p.z(), 0};
    }
    case QMetaType::QVector4D: {
        const auto p = v.value<QVector4D>();
        return {p.x(), p.y(), p.z(), p.w()};
    }
    case QMetaType::QQuaternion: {
        const auto q = v.value<QQuaternion>();
        return {q.scalar(), q.x(), q.y(), q.z()};
    }
    default:
        break;
    }
    return {0, 0, 0, 0};
}

QVariant variantOf(int typeId, const Components &c) {
    switch (typeId) {
    case QMetaType::QVector2D:
        return QVariant::fromValue(QVector2D(c[0], c[1]));
    case QMetaType::QVector3D:
        return QVariant::fromValue(QVector3D(c[0], c[1], c[2]));
    case QMetaType::QVector4D:
        return QVariant::fromValue(QVector4D(c[0], c[1], c[2], c[3]));
    case QMetaType::QQuaternion:
        return QVariant::fromValue(QQuaternion(c[0], c[1], c[2], c[3]));
    default:
        break;
    }
    return QVariant();
}

Value makeValue(Runtime &rt, const QVariant &variant);

// Reads a value of the kind from a script value: the JavaScript form of a value of any of the types, an object
// with the fields, an array of numbers, or a string of numbers separated by commas ("1, 2, 3").
bool readComponents(Runtime &rt, const Kind &kind, const Value &value, Components &out) {
    Components c{0, 0, 0, 0};
    if (value.isString()) {
        const QStringList parts = value.asString().split(QLatin1Char(','));
        if (parts.size() != kind.count)
            return false;
        for (int i = 0; i < kind.count; ++i) {
            bool ok = false;
            c[static_cast<std::size_t>(i)] = parts.at(i).trimmed().toFloat(&ok);
            if (!ok)
                return false;
        }
        out = c;
        return true;
    }
    if (!value.isObject())
        return false;
    Object *o = value.asObject();
    if (o->cls == Object::Class::Host && kindOf(o->variant.metaType().id())) {
        const Kind *from = kindOf(o->variant.metaType().id());
        const Components source = componentsOf(o->variant);
        // A quaternion keeps its scalar first; between vectors, the components line up.
        if ((from->typeId == QMetaType::QQuaternion) != (kind.typeId == QMetaType::QQuaternion))
            return false;
        out = source;
        return true;
    }
    if (o->cls == Object::Class::Array) {
        if (static_cast<int>(o->elements.size()) < kind.count)
            return false;
        for (int i = 0; i < kind.count; ++i)
            c[static_cast<std::size_t>(i)] = static_cast<float>(rt.toNumber(o->elements[static_cast<std::size_t>(i)]));
        out = c;
        return true;
    }
    for (int i = 0; i < kind.count; ++i) {
        const QString key = QLatin1String(kind.fields[i]);
        if (!o->ownProperty(key))
            return false;
        c[static_cast<std::size_t>(i)] = static_cast<float>(rt.toNumber(rt.getFromObject(o, key, value)));
    }
    out = c;
    return true;
}

double number(Runtime &rt, const Values &args, std::size_t i) { return rt.toNumber(QtJSPrivate::argument(args, i)); }

// Adds the methods of Qt's vector types to the JavaScript form of a vector.
void addVectorMethods(Runtime &rt, Object *o, const Kind &kind, const Components &c) {
    using QtJSPrivate::addMethod;
    const int n = kind.count;
    const int typeId = kind.typeId;
    const auto binary = [&](const char *name, auto op) {
        addMethod(rt, o, QLatin1String(name), 1,
                  [c, n, typeId, op](Runtime &r, const Value &, const Values &args, Object *) {
                      Components other{0, 0, 0, 0};
                      const Value a = QtJSPrivate::argument(args, 0);
                      const bool isScalar = a.isNumber();
                      if (!isScalar && !readComponents(r, *kindOf(typeId), a, other))
                          return Value();
                      Components result{0, 0, 0, 0};
                      for (int i = 0; i < n; ++i) {
                          const auto k = static_cast<std::size_t>(i);
                          result[k] = op(c[k], isScalar ? static_cast<float>(r.toNumber(a)) : other[k]);
                      }
                      return makeValue(r, variantOf(typeId, result));
                  });
    };
    binary("plus", [](float a, float b) { return a + b; });
    binary("minus", [](float a, float b) { return a - b; });
    binary("times", [](float a, float b) { return a * b; });
    addMethod(rt, o, QStringLiteral("dotProduct"), 1,
              [c, n, typeId](Runtime &r, const Value &, const Values &args, Object *) {
                  Components other{0, 0, 0, 0};
                  if (!readComponents(r, *kindOf(typeId), QtJSPrivate::argument(args, 0), other))
                      return Value::number(0);
                  double sum = 0;
                  for (int i = 0; i < n; ++i)
                      sum += static_cast<double>(c[static_cast<std::size_t>(i)] * other[static_cast<std::size_t>(i)]);
                  return Value::number(sum);
              });
    addMethod(rt, o, QStringLiteral("length"), 0, [c, n](Runtime &, const Value &, const Values &, Object *) {
        double sum = 0;
        for (int i = 0; i < n; ++i)
            sum += static_cast<double>(c[static_cast<std::size_t>(i)] * c[static_cast<std::size_t>(i)]);
        return Value::number(std::sqrt(sum));
    });
    addMethod(rt, o, QStringLiteral("normalized"), 0,
              [c, n, typeId](Runtime &r, const Value &, const Values &, Object *) {
                  double sum = 0;
                  for (int i = 0; i < n; ++i)
                      sum += static_cast<double>(c[static_cast<std::size_t>(i)] * c[static_cast<std::size_t>(i)]);
                  const double length = std::sqrt(sum);
                  Components result = c;
                  if (length > 0)
                      for (int i = 0; i < n; ++i)
                          result[static_cast<std::size_t>(i)] =
                              static_cast<float>(static_cast<double>(c[static_cast<std::size_t>(i)]) / length);
                  return makeValue(r, variantOf(typeId, result));
              });
    addMethod(rt, o, QStringLiteral("fuzzyEquals"), 2,
              [c, n, typeId](Runtime &r, const Value &, const Values &args, Object *) {
                  Components other{0, 0, 0, 0};
                  if (!readComponents(r, *kindOf(typeId), QtJSPrivate::argument(args, 0), other))
                      return Value::boolean(false);
                  const double epsilon = args.size() > 1 ? number(r, args, 1) : 0.00001;
                  for (int i = 0; i < n; ++i)
                      if (std::abs(static_cast<double>(c[static_cast<std::size_t>(i)] -
                                                       other[static_cast<std::size_t>(i)])) > epsilon)
                          return Value::boolean(false);
                  return Value::boolean(true);
              });
    if (typeId == QMetaType::QVector3D) {
        addMethod(rt, o, QStringLiteral("crossProduct"), 1,
                  [c](Runtime &r, const Value &, const Values &args, Object *) {
                      Components other{0, 0, 0, 0};
                      if (!readComponents(r, *kindOf(QMetaType::QVector3D), QtJSPrivate::argument(args, 0), other))
                          return Value();
                      const QVector3D v =
                          QVector3D::crossProduct(QVector3D(c[0], c[1], c[2]), QVector3D(other[0], other[1], other[2]));
                      return makeValue(r, QVariant::fromValue(v));
                  });
    }
}

void addQuaternionMethods(Runtime &rt, Object *o, const Components &c) {
    using QtJSPrivate::addMethod;
    const QQuaternion q(c[0], c[1], c[2], c[3]);
    addMethod(rt, o, QStringLiteral("times"), 1, [q](Runtime &r, const Value &, const Values &args, Object *) {
        const Value a = QtJSPrivate::argument(args, 0);
        if (a.isNumber())
            return makeValue(r, QVariant::fromValue(q * static_cast<float>(r.toNumber(a))));
        Components other{0, 0, 0, 0};
        if (readComponents(r, *kindOf(QMetaType::QQuaternion), a, other))
            return makeValue(r, QVariant::fromValue(q * QQuaternion(other[0], other[1], other[2], other[3])));
        if (readComponents(r, *kindOf(QMetaType::QVector3D), a, other))
            return makeValue(r, QVariant::fromValue(q.rotatedVector(QVector3D(other[0], other[1], other[2]))));
        return Value();
    });
    addMethod(rt, o, QStringLiteral("dotProduct"), 1, [q](Runtime &r, const Value &, const Values &args, Object *) {
        Components other{0, 0, 0, 0};
        if (!readComponents(r, *kindOf(QMetaType::QQuaternion), QtJSPrivate::argument(args, 0), other))
            return Value::number(0);
        return Value::number(
            static_cast<double>(QQuaternion::dotProduct(q, QQuaternion(other[0], other[1], other[2], other[3]))));
    });
    addMethod(rt, o, QStringLiteral("length"), 0, [q](Runtime &, const Value &, const Values &, Object *) {
        return Value::number(static_cast<double>(q.length()));
    });
    addMethod(rt, o, QStringLiteral("normalized"), 0, [q](Runtime &r, const Value &, const Values &, Object *) {
        return makeValue(r, QVariant::fromValue(q.normalized()));
    });
    addMethod(rt, o, QStringLiteral("inverted"), 0, [q](Runtime &r, const Value &, const Values &, Object *) {
        return makeValue(r, QVariant::fromValue(q.inverted()));
    });
    addMethod(rt, o, QStringLiteral("conjugated"), 0, [q](Runtime &r, const Value &, const Values &, Object *) {
        return makeValue(r, QVariant::fromValue(q.conjugated()));
    });
    addMethod(rt, o, QStringLiteral("toEulerAngles"), 0, [q](Runtime &r, const Value &, const Values &, Object *) {
        return makeValue(r, QVariant::fromValue(q.toEulerAngles()));
    });
}

// The JavaScript form of a vector or quaternion: its fields as numbers, Qt's methods, and its text as
// toString() gives it ("QVector3D(1, 2, 3)").
Value makeValue(Runtime &rt, const QVariant &variant) {
    const Kind *kind = kindOf(variant.metaType().id());
    if (!kind)
        return Value();
    const Components c = componentsOf(variant);
    Object *o = rt.heap.make<Object>(rt.objectProto, Object::Class::Host);
    o->variant = variant;
    QStringList parts;
    for (int i = 0; i < kind->count; ++i) {
        const auto k = static_cast<std::size_t>(i);
        o->setOwn(QLatin1String(kind->fields[i]), Value::number(static_cast<double>(c[k])));
        parts.append(QString::number(static_cast<double>(c[k])));
    }
    const QString text =
        QString::fromLatin1(kind->typeName) + QLatin1Char('(') + parts.join(QStringLiteral(", ")) + QLatin1Char(')');
    QtJSPrivate::addMethod(rt, o, QStringLiteral("toString"), 0,
                           [text](Runtime &, const Value &, const Values &, Object *) { return Value::string(text); });
    if (kind->typeId == QMetaType::QQuaternion)
        addQuaternionMethods(rt, o, c);
    else
        addVectorMethods(rt, o, *kind, c);
    return Value::object(o);
}

} // namespace

namespace QtQuickPrivate {

void registerVectorValueTypeWriters() {
    for (const Kind &kind : kinds) {
        const Kind *k = &kind;
        QtQmlPrivate::registerValueTypeWriter(
            kind.typeId, [k](Runtime *rt, QVariant *value, const QString &field, const Value &v) {
                for (int i = 0; i < k->count; ++i) {
                    if (field == QLatin1String(k->fields[i])) {
                        Components c = componentsOf(*value);
                        c[static_cast<std::size_t>(i)] = static_cast<float>(rt->toNumber(v));
                        *value = variantOf(k->typeId, c);
                        return true;
                    }
                }
                return false;
            });
    }
}

void installVectorValueTypes(Runtime *rt) {
    auto previousFrom = rt->fromVariantHook;
    rt->fromVariantHook = [rt, previousFrom](const QVariant &variant, Value *out) {
        if (kindOf(variant.metaType().id())) {
            *out = makeValue(*rt, variant);
            return true;
        }
        return previousFrom ? previousFrom(variant, out) : false;
    };
    auto previousTo = rt->toVariantHook;
    rt->toVariantHook = [rt, previousTo](const Value &value, QMetaType target, QVariant *out) {
        if (const Kind *kind = kindOf(target.id())) {
            Components c{0, 0, 0, 0};
            if (readComponents(*rt, *kind, value, c)) {
                *out = variantOf(kind->typeId, c);
                return true;
            }
            if (value.isUndefined() || value.isNull()) {
                *out = variantOf(kind->typeId, kind->typeId == QMetaType::QQuaternion ? Components{1, 0, 0, 0}
                                                                                      : Components{0, 0, 0, 0});
                return true;
            }
        }
        return previousTo ? previousTo(value, target, out) : false;
    };
    const Value qtValue = rt->getFromObject(rt->global, QStringLiteral("Qt"), Value::object(rt->global));
    if (!qtValue.isObject())
        return;
    Object *qt = qtValue.asObject();
    for (const Kind &kind : kinds) {
        const Kind *k = &kind;
        const QString name = kind.typeId == QMetaType::QQuaternion ? QStringLiteral("quaternion")
                                                                   : QStringLiteral("vector%1d").arg(kind.count);
        QtJSPrivate::addMethod(*rt, qt, name, kind.count, [k](Runtime &r, const Value &, const Values &args, Object *) {
            Components c{0, 0, 0, 0};
            for (int i = 0; i < k->count; ++i)
                c[static_cast<std::size_t>(i)] = static_cast<float>(number(r, args, static_cast<std::size_t>(i)));
            return makeValue(r, variantOf(k->typeId, c));
        });
    }
}

} // namespace QtQuickPrivate
