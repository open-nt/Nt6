// MIT License - see LICENSE
#pragma once

#include <QtCore/qmetaobject.h>
#include <QtCore/qobject.h>
#include <QtCore/qpointer.h>
#include <QtCore/qstring.h>
#include <QtCore/qvariant.h>

class QQmlContext;
class QQmlEngine;

class QQmlProperty {
public:
    enum PropertyTypeCategory { InvalidCategory, List, Object, Normal };
    enum Type { Invalid, Property, SignalProperty };

    QQmlProperty();
    explicit QQmlProperty(QObject *object);
    QQmlProperty(QObject *object, const QString &name);
    QQmlProperty(QObject *object, const QString &name, QQmlContext *context);
    QQmlProperty(QObject *object, const QString &name, QQmlEngine *engine);

    bool operator==(const QQmlProperty &other) const;
    bool operator!=(const QQmlProperty &other) const { return !(*this == other); }

    Type type() const;
    bool isValid() const { return type() != Invalid; }
    bool isProperty() const { return type() == Property; }
    bool isSignalProperty() const { return type() == SignalProperty; }

    int propertyType() const;
    QMetaType propertyMetaType() const;
    PropertyTypeCategory propertyTypeCategory() const;
    const char *propertyTypeName() const;

    QString name() const;
    QObject *object() const { return m_object.data(); }
    int index() const { return m_index; }
    QMetaProperty property() const;
    QMetaMethod method() const;

    QVariant read() const;
    static QVariant read(const QObject *object, const QString &name);
    bool write(const QVariant &value) const;
    static bool write(QObject *object, const QString &name, const QVariant &value);
    bool reset() const;

    bool hasNotifySignal() const;
    bool needsNotifySignal() const;
    bool connectNotifySignal(QObject *dest, const char *slot) const;
    bool connectNotifySignal(QObject *dest, int method) const;

    bool isWritable() const;
    bool isDesignable() const;
    bool isResettable() const;

private:
    void resolve(QObject *object, const QString &name);

    QPointer<QObject> m_object;
    QString m_name;
    int m_index = -1;
    bool m_signal = false;
};
