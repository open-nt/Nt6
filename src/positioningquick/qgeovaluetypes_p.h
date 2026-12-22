// MIT License - see LICENSE
//
// The value types of the QtPositioning and QtLocation QML modules (coordinate, geoShape, geoRectangle, geoCircle,
// geoPath, geoPolygon, geoSatelliteInfo, route, routeSegment, routeManeuver): C++ gadgets that scripts read and
// change field by field, call methods on, and hand back to C++ as they are. Not part of the public API.
#pragma once

#include "qjsruntime_p.h"

#include <QtCore/qlist.h>
#include <QtCore/qmetatype.h>
#include <QtCore/qstring.h>
#include <QtCore/qvariant.h>
#include <QtPositioning/qgeocoordinate.h>

#include <functional>
#include <vector>

namespace QtPositioningQuickPrivate {

using QtJSPrivate::Runtime;
using QtJSPrivate::Value;
using QtJSPrivate::Values;

struct ValueField {
    QString name;
    std::function<Value(Runtime &rt, const QVariant &self)> get;
    // Null for a field that scripts only read.
    std::function<void(Runtime &rt, QVariant &self, const Value &value)> set;
};

struct ValueMethod {
    QString name;
    int length = 0;
    // May change self, which is the value the script holds.
    std::function<Value(Runtime &rt, QVariant &self, const Values &args)> call;
};

struct ValueType {
    QMetaType type;
    QString name; // the name toString() gives when the type has no toString of its own
    std::vector<ValueField> fields;
    std::vector<ValueMethod> methods;

    const ValueField *field(const QString &key) const;
    const ValueMethod *method(const QString &key) const;
};

// Registers a value type; QtPositioning and QtLocation do so once, before any engine runs a script.
void registerValueType(ValueType type);

// Lets a variant of `from` stand for `to`, for a value handed to a property of another type (a geoRectangle
// for a geoShape); the converter returns false if this value cannot.
void registerConversion(QMetaType from, QMetaType to, std::function<bool(const QVariant &in, QVariant *out)> convert);

// Registers QList<T> as an array of T.
template <typename T> void registerListType();

// Installs the conversions on an engine's runtime, after those already there.
void installValueHooks(Runtime *rt);

// An argument of a native function as T, or T() when it is missing.
template <typename T> T argument(Runtime &rt, const Values &args, std::size_t index) {
    if (index >= args.size())
        return T();
    return rt.toVariant(args[index], QMetaType::fromType<T>()).template value<T>();
}

// Helpers that build fields from getters and setters of the gadget.
template <typename T, typename R> ValueField readOnly(const char *name, R (T::*getter)() const) {
    return ValueField{QString::fromLatin1(name),
                      [getter](Runtime &rt, const QVariant &self) {
                          using Result = std::decay_t<R>;
                          return rt.fromVariant(QVariant::fromValue(Result((self.value<T>().*getter)())));
                      },
                      nullptr};
}

template <typename T, typename R, typename A>
ValueField readWrite(const char *name, R (T::*getter)() const, void (T::*setter)(A)) {
    ValueField f = readOnly<T, R>(name, getter);
    f.set = [setter](Runtime &rt, QVariant &self, const Value &value) {
        using Arg = std::decay_t<A>;
        T t = self.value<T>();
        (t.*setter)(rt.toVariant(value, QMetaType::fromType<Arg>()).template value<Arg>());
        self = QVariant::fromValue(t);
    };
    return f;
}

// Fields from functions of the value: get(const T &) returns what the script reads, and set(T &, Runtime &,
// const Value &) changes the value.
template <typename T, typename G> ValueField getter(const char *name, G get) {
    return ValueField{
        QString::fromLatin1(name),
        [get](Runtime &rt, const QVariant &self) { return rt.fromVariant(QVariant::fromValue(get(self.value<T>()))); },
        nullptr};
}

template <typename T, typename G, typename S> ValueField accessor(const char *name, G get, S set) {
    ValueField f = getter<T>(name, get);
    f.set = [set](Runtime &rt, QVariant &self, const Value &value) {
        T t = self.value<T>();
        set(t, rt, value);
        self = QVariant::fromValue(t);
    };
    return f;
}

template <typename T>
ValueMethod method(const char *name, int length, std::function<Value(Runtime &rt, T &self, const Values &args)> fn) {
    return ValueMethod{QString::fromLatin1(name), length, [fn](Runtime &rt, QVariant &self, const Values &args) {
                           T t = self.value<T>();
                           const Value result = fn(rt, t, args);
                           self = QVariant::fromValue(t);
                           return result;
                       }};
}

void registerListConverter(QMetaType listType, QMetaType elementType,
                           std::function<QVariantList(const QVariant &list)> split,
                           std::function<QVariant(const QVariantList &items)> join);

template <typename T> void registerListType() {
    registerListConverter(
        QMetaType::fromType<QList<T>>(), QMetaType::fromType<T>(),
        [](const QVariant &list) {
            QVariantList out;
            for (const T &item : list.value<QList<T>>())
                out.append(QVariant::fromValue(item));
            return out;
        },
        [](const QVariantList &items) {
            QList<T> out;
            for (const QVariant &item : items)
                out.append(item.value<T>());
            return QVariant::fromValue(out);
        });
}

// Registers coordinate, the shapes and geoSatelliteInfo; called once by QtPositioning.
void registerPositioningValueTypes();

} // namespace QtPositioningQuickPrivate
