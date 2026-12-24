// MIT License - see LICENSE
#pragma once

#include <QtCore/qhash.h>
#include <QtCore/qobject.h>
#include <QtCore/qstringlist.h>
#include <QtCore/qvariant.h>
#include <QtQml/qtqmlglobal.h>

class QQmlPropertyMap : public QObject {
    Q_OBJECT
public:
    explicit QQmlPropertyMap(QObject *parent = nullptr);
    ~QQmlPropertyMap() override;

    QVariant value(const QString &key) const;
    void insert(const QString &key, const QVariant &value);
    void insert(const QVariantHash &values);
    void clear(const QString &key);
    void freeze();

    QStringList keys() const;
    qsizetype count() const;
    qsizetype size() const;
    bool isEmpty() const;
    bool contains(const QString &key) const;

    QVariant &operator[](const QString &key);
    QVariant operator[](const QString &key) const;

signals:
    /*!
        This signal is emitted when QML code changes the value of \a key to \a value. Changes made from C++ with
        insert() do not emit it.
    */
    void valueChanged(const QString &key, const QVariant &value) {
        emitSignal(&QQmlPropertyMap::valueChanged, key, value);
    }

protected:
    /*!
        Constructs a map for the subclass \a derived with the parent \a parent. Subclasses pass themselves, so
        that their own properties, signals and slots stay reachable from QML beside the keys of the map.
    */
    template <class DerivedType> QQmlPropertyMap(DerivedType *derived, QObject *parent) : QQmlPropertyMap(parent) {
        static_assert(std::is_base_of_v<QQmlPropertyMap, DerivedType>, "DerivedType must derive from QQmlPropertyMap");
        (void)derived;
    }

    virtual QVariant updateValue(const QString &key, const QVariant &input);

private:
    friend class QtQmlPrivate::EngineData;
    bool acceptsKey(const QString &key) const;
    void writeFromQml(const QString &key, const QVariant &value);

    QStringList m_keys; // in the order of their insertion
    QHash<QString, QVariant> m_values;
    bool m_frozen = false;
};
