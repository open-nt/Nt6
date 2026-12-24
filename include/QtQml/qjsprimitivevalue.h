// MIT License - see LICENSE
#pragma once

#include <QtCore/qmetatype.h>
#include <QtCore/qstring.h>
#include <QtCore/qvariant.h>
#include <QtQml/qtqmlglobal.h>

#include <cstddef>

/*!
    \class QJSPrimitiveUndefined
    \inmodule NtQml
    \brief The QJSPrimitiveUndefined class is the JavaScript \c undefined, for constructing a QJSPrimitiveValue.

    \differences
    None.
    \enddifferences
*/
struct QJSPrimitiveUndefined {};

/*!
    \class QJSPrimitiveNull
    \inmodule NtQml
    \brief The QJSPrimitiveNull class is the JavaScript \c null, for constructing a QJSPrimitiveValue.

    \differences
    None.
    \enddifferences
*/
struct QJSPrimitiveNull {};

class QJSPrimitiveValue {
public:
    enum Type : quint8 { Undefined, Null, Boolean, Integer, Double, String };

    /*!
        Constructs the value \c undefined.
    */
    QJSPrimitiveValue() = default;
    /*!
        Constructs the value \c undefined.
    */
    QJSPrimitiveValue(QJSPrimitiveUndefined) {}
    /*!
        Constructs the value \c null.
    */
    QJSPrimitiveValue(QJSPrimitiveNull) : m_type(Null) {}
    /*!
        Constructs the boolean \a value.
    */
    QJSPrimitiveValue(bool value) : m_type(Boolean), m_bool(value) {}
    /*!
        Constructs the integer \a value.
    */
    QJSPrimitiveValue(int value) : m_type(Integer), m_int(value) {}
    /*!
        Constructs the number \a value.
    */
    QJSPrimitiveValue(double value) : m_type(Double), m_double(value) {}
    /*!
        Constructs the string \a value.
    */
    QJSPrimitiveValue(const QString &value) : m_type(String), m_string(value) {}
    explicit QJSPrimitiveValue(QMetaType type, const void *value);
    explicit QJSPrimitiveValue(const QVariant &variant);

    /*!
        Returns the type of the value.
    */
    Type type() const { return m_type; }
    QMetaType metaType() const;
    void *data();
    const void *data() const;
    /*!
        Returns a pointer to the stored value, as data() does.
    */
    const void *constData() const { return data(); }

    bool toBoolean() const;
    int toInteger() const;
    double toDouble() const;
    QString toString() const;
    QVariant toVariant() const;

    bool strictlyEquals(const QJSPrimitiveValue &other) const;
    bool equals(const QJSPrimitiveValue &other) const;

    QJSPrimitiveValue operator+() const;
    QJSPrimitiveValue operator-() const;
    QJSPrimitiveValue &operator++();
    QJSPrimitiveValue operator++(int);
    QJSPrimitiveValue &operator--();
    QJSPrimitiveValue operator--(int);

    /*!
        Returns \a lhs and \a rhs concatenated as strings if either is a string, and their sum as numbers otherwise.
    */
    friend QJSPrimitiveValue operator+(const QJSPrimitiveValue &lhs, const QJSPrimitiveValue &rhs);
    /*!
        Returns \a rhs subtracted from \a lhs, both converted to numbers.
    */
    friend QJSPrimitiveValue operator-(const QJSPrimitiveValue &lhs, const QJSPrimitiveValue &rhs);
    /*!
        Returns \a lhs multiplied by \a rhs, both converted to numbers.
    */
    friend QJSPrimitiveValue operator*(const QJSPrimitiveValue &lhs, const QJSPrimitiveValue &rhs);
    /*!
        Returns \a lhs divided by \a rhs, both converted to numbers. The result is a number even when both are
        integers.
    */
    friend QJSPrimitiveValue operator/(const QJSPrimitiveValue &lhs, const QJSPrimitiveValue &rhs);
    /*!
        Returns the remainder of \a lhs divided by \a rhs, both converted to numbers, with the sign of \a lhs.
    */
    friend QJSPrimitiveValue operator%(const QJSPrimitiveValue &lhs, const QJSPrimitiveValue &rhs);

    /*!
        Returns \c true if \a lhs and \a rhs are strictly equal, as \c{===} compares them.
    */
    friend bool operator==(const QJSPrimitiveValue &lhs, const QJSPrimitiveValue &rhs) {
        return lhs.strictlyEquals(rhs);
    }
    /*!
        Returns \c true if \a lhs and \a rhs are not strictly equal, as \c{!==} compares them.
    */
    friend bool operator!=(const QJSPrimitiveValue &lhs, const QJSPrimitiveValue &rhs) {
        return !lhs.strictlyEquals(rhs);
    }
    /*!
        Returns \c true if \a lhs is less than \a rhs: two strings compare by their UTF-16 code units, anything else
        as numbers, and NaN is never less or greater.
    */
    friend bool operator<(const QJSPrimitiveValue &lhs, const QJSPrimitiveValue &rhs);
    /*!
        Returns \c true if \a lhs is greater than \a rhs, compared as operator<() does.
    */
    friend bool operator>(const QJSPrimitiveValue &lhs, const QJSPrimitiveValue &rhs);
    /*!
        Returns \c true if \a lhs is less than or equal to \a rhs, compared as operator<() does.
    */
    friend bool operator<=(const QJSPrimitiveValue &lhs, const QJSPrimitiveValue &rhs);
    /*!
        Returns \c true if \a lhs is greater than or equal to \a rhs, compared as operator<() does.
    */
    friend bool operator>=(const QJSPrimitiveValue &lhs, const QJSPrimitiveValue &rhs);

private:
    bool isNumeric() const;
    bool isIntegral() const; // null, booleans and integers, which add up as integers

    Type m_type = Undefined;
    bool m_bool = false;
    int m_int = 0;
    double m_double = 0;
    QString m_string;
};

Q_DECLARE_METATYPE(QJSPrimitiveValue)
