// MIT License - see LICENSE
#include <QtQml/qjsprimitivevalue.h>

#include "qjsruntime_p.h"

#include <cmath>
#include <limits>

using QtJSPrivate::Runtime;

/*!
    \class QJSPrimitiveValue
    \inmodule NtQml
    \since 6.1
    \brief The QJSPrimitiveValue class is a JavaScript primitive value: \c undefined, \c null, a boolean, a
    number or a string.

    A QJSPrimitiveValue computes with the rules of JavaScript without an engine: \c{+} concatenates when either
    side is a string, the other operators convert to numbers, and the comparisons and equals() follow the language.
    Integers stay integers while the result fits.

    \code
    QJSPrimitiveValue a(3);
    QJSPrimitiveValue b(QStringLiteral("4"));
    (a + b).toString();   // "34"
    (a * b).toInteger();  // 12
    a.equals(QJSPrimitiveValue(3.0)); // true
    \endcode

    \differences
    QJSEngine has no \c toPrimitiveValue() or \c fromPrimitiveValue(); convert through toVariant() and the
    QVariant constructor. The constructor that takes a QMetaType and a pointer, and the QVariant constructor,
    understand the types listed in Type and the C++ arithmetic types; any other value becomes \c undefined.
    \enddifferences
*/

/*!
    \enum QJSPrimitiveValue::Type

    The type of a value.

    \value Undefined \c undefined.
    \value Null \c null.
    \value Boolean \c true or \c false.
    \value Integer A number that is a 32-bit integer.
    \value Double Any other number.
    \value String A string.
*/

namespace {

double toInt32Double(double d) {
    if (!std::isfinite(d))
        return 0;
    d = std::trunc(d);
    d = std::fmod(d, 4294967296.0);
    if (d < 0)
        d += 4294967296.0;
    if (d >= 2147483648.0)
        d -= 4294967296.0;
    return d;
}

QJSPrimitiveValue fromNumber(double d) {
    if (d >= std::numeric_limits<int>::min() && d <= std::numeric_limits<int>::max() && std::trunc(d) == d &&
        !(d == 0 && std::signbit(d)))
        return QJSPrimitiveValue(static_cast<int>(d));
    return QJSPrimitiveValue(d);
}

} // namespace

/*!
    Constructs a value from the value of type \a type at \a value. Booleans, integer and floating-point types,
    strings and \c{std::nullptr_t} are understood; anything else makes \c undefined.
*/
QJSPrimitiveValue::QJSPrimitiveValue(QMetaType type, const void *value)
    : QJSPrimitiveValue(value ? QVariant(type, value) : QVariant()) {}

/*!
    Constructs a value from \a variant: an invalid variant is \c undefined, a null pointer is \c null, and
    booleans, numbers and strings keep their value. Any other variant makes \c undefined.
*/
QJSPrimitiveValue::QJSPrimitiveValue(const QVariant &variant) {
    if (!variant.isValid())
        return;
    switch (variant.metaType().id()) {
    case QMetaType::Nullptr:
        m_type = Null;
        break;
    case QMetaType::Bool:
        m_type = Boolean;
        m_bool = variant.toBool();
        break;
    case QMetaType::Int:
    case QMetaType::Short:
    case QMetaType::UShort:
    case QMetaType::SChar:
    case QMetaType::UChar:
        m_type = Integer;
        m_int = variant.toInt();
        break;
    case QMetaType::UInt:
    case QMetaType::Long:
    case QMetaType::ULong:
    case QMetaType::LongLong:
    case QMetaType::ULongLong:
    case QMetaType::Float:
    case QMetaType::Double:
        *this = fromNumber(variant.toDouble());
        if (variant.metaType().id() == QMetaType::Double || variant.metaType().id() == QMetaType::Float) {
            m_type = Double;
            m_double = variant.toDouble();
        }
        break;
    case QMetaType::QString:
    case QMetaType::QChar:
    case QMetaType::QByteArray:
        m_type = String;
        m_string = variant.toString();
        break;
    default:
        if (variant.metaType() == QMetaType::fromType<QJSPrimitiveValue>())
            *this = *static_cast<const QJSPrimitiveValue *>(variant.constData());
        break;
    }
}

/*!
    Returns the meta-type of the stored value: none for \c undefined, \c{std::nullptr_t} for \c null, then
    \c bool, \c int, \c double or QString.
*/
QMetaType QJSPrimitiveValue::metaType() const {
    switch (m_type) {
    case Undefined:
        break;
    case Null:
        return QMetaType::fromType<std::nullptr_t>();
    case Boolean:
        return QMetaType::fromType<bool>();
    case Integer:
        return QMetaType::fromType<int>();
    case Double:
        return QMetaType::fromType<double>();
    case String:
        return QMetaType::fromType<QString>();
    }
    return QMetaType();
}

namespace {
std::nullptr_t g_null = nullptr;
} // namespace

/*!
    Returns a pointer to the stored value, of the type metaType() names, or \c nullptr for \c undefined.
*/
void *QJSPrimitiveValue::data() {
    switch (m_type) {
    case Undefined:
        break;
    case Null:
        return &g_null;
    case Boolean:
        return &m_bool;
    case Integer:
        return &m_int;
    case Double:
        return &m_double;
    case String:
        return &m_string;
    }
    return nullptr;
}

/*!
    \overload
*/
const void *QJSPrimitiveValue::data() const { return const_cast<QJSPrimitiveValue *>(this)->data(); }

/*!
    Returns the value as JavaScript converts it to a boolean: \c undefined, \c null, \c false, 0, NaN and the empty
    string are \c false.
*/
bool QJSPrimitiveValue::toBoolean() const {
    switch (m_type) {
    case Undefined:
    case Null:
        return false;
    case Boolean:
        return m_bool;
    case Integer:
        return m_int != 0;
    case Double:
        return m_double != 0 && !std::isnan(m_double);
    case String:
        return !m_string.isEmpty();
    }
    return false;
}

/*!
    Returns the value converted to a number and then to a 32-bit integer, as JavaScript's bitwise operators
    convert it: NaN and the infinities are 0, and larger numbers wrap.
*/
int QJSPrimitiveValue::toInteger() const {
    if (m_type == Integer)
        return m_int;
    return static_cast<int>(toInt32Double(toDouble()));
}

/*!
    Returns the value as JavaScript converts it to a number: \c undefined is NaN, \c null is 0, and a string is
    parsed as a numeric literal (NaN if it is not one).
*/
double QJSPrimitiveValue::toDouble() const {
    switch (m_type) {
    case Undefined:
        return std::numeric_limits<double>::quiet_NaN();
    case Null:
        return 0;
    case Boolean:
        return m_bool ? 1 : 0;
    case Integer:
        return m_int;
    case Double:
        return m_double;
    case String:
        return Runtime::stringToNumber(m_string);
    }
    return 0;
}

/*!
    Returns the value as JavaScript converts it to a string: \c{"undefined"}, \c{"null"}, \c{"true"},
    \c{"false"}, or the shortest form of a number that reads back the same.
*/
QString QJSPrimitiveValue::toString() const {
    switch (m_type) {
    case Undefined:
        return QStringLiteral("undefined");
    case Null:
        return QStringLiteral("null");
    case Boolean:
        return m_bool ? QStringLiteral("true") : QStringLiteral("false");
    case Integer:
        return QString::number(m_int);
    case Double:
        return Runtime::numberToString(m_double);
    case String:
        return m_string;
    }
    return QString();
}

/*!
    Returns the value as a QVariant: invalid for \c undefined, \c{std::nullptr_t} for \c null, and otherwise the
    stored \c bool, \c int, \c double or QString.
*/
QVariant QJSPrimitiveValue::toVariant() const {
    if (m_type == Undefined)
        return QVariant();
    return QVariant(metaType(), data());
}

bool QJSPrimitiveValue::isNumeric() const { return m_type == Integer || m_type == Double; }

bool QJSPrimitiveValue::isIntegral() const { return m_type == Null || m_type == Boolean || m_type == Integer; }

/*!
    Returns \c true if this value and \a other are strictly equal, as \c{===} compares them: of the same type and
    value, where integers and other numbers compare as numbers, and NaN equals nothing.
*/
bool QJSPrimitiveValue::strictlyEquals(const QJSPrimitiveValue &other) const {
    if (isNumeric() && other.isNumeric())
        return toDouble() == other.toDouble();
    if (m_type != other.m_type)
        return false;
    switch (m_type) {
    case Undefined:
    case Null:
        return true;
    case Boolean:
        return m_bool == other.m_bool;
    case String:
        return m_string == other.m_string;
    case Integer:
    case Double:
        break;
    }
    return false;
}

/*!
    Returns \c true if this value and \a other are equal, as \c{==} compares them: \c null equals \c undefined,
    and a boolean or a string is compared with a number as a number.
*/
bool QJSPrimitiveValue::equals(const QJSPrimitiveValue &other) const {
    const bool thisNullish = m_type == Undefined || m_type == Null;
    const bool otherNullish = other.m_type == Undefined || other.m_type == Null;
    if (thisNullish || otherNullish)
        return thisNullish && otherNullish;
    if (m_type == String && other.m_type == String)
        return m_string == other.m_string;
    if (m_type == Boolean && other.m_type == Boolean)
        return m_bool == other.m_bool;
    return toDouble() == other.toDouble();
}

/*!
    Returns the value converted to a number, as unary \c{+} does.
*/
QJSPrimitiveValue QJSPrimitiveValue::operator+() const {
    if (m_type == Integer || m_type == Double)
        return *this;
    if (isIntegral())
        return QJSPrimitiveValue(toInteger());
    return fromNumber(toDouble());
}

/*!
    Returns the value converted to a number and negated, as unary \c{-} does.
*/
QJSPrimitiveValue QJSPrimitiveValue::operator-() const {
    if (isIntegral() && toInteger() != 0 && toInteger() != std::numeric_limits<int>::min())
        return QJSPrimitiveValue(-toInteger());
    return QJSPrimitiveValue(-toDouble());
}

/*!
    Adds one to the value, converted to a number, and returns a reference to it.
*/
QJSPrimitiveValue &QJSPrimitiveValue::operator++() {
    *this = +*this + QJSPrimitiveValue(1);
    return *this;
}

/*!
    Adds one to the value, converted to a number, and returns the value it had, converted to a number.
*/
QJSPrimitiveValue QJSPrimitiveValue::operator++(int) {
    const QJSPrimitiveValue old = +*this;
    *this = old + QJSPrimitiveValue(1);
    return old;
}

/*!
    Subtracts one from the value, converted to a number, and returns a reference to it.
*/
QJSPrimitiveValue &QJSPrimitiveValue::operator--() {
    *this = +*this - QJSPrimitiveValue(1);
    return *this;
}

/*!
    Subtracts one from the value, converted to a number, and returns the value it had, converted to a number.
*/
QJSPrimitiveValue QJSPrimitiveValue::operator--(int) {
    const QJSPrimitiveValue old = +*this;
    *this = old - QJSPrimitiveValue(1);
    return old;
}

QJSPrimitiveValue operator+(const QJSPrimitiveValue &lhs, const QJSPrimitiveValue &rhs) {
    if (lhs.m_type == QJSPrimitiveValue::String || rhs.m_type == QJSPrimitiveValue::String)
        return QJSPrimitiveValue(lhs.toString() + rhs.toString());
    if (lhs.isIntegral() && rhs.isIntegral()) {
        const qint64 sum = qint64(lhs.toInteger()) + qint64(rhs.toInteger());
        return fromNumber(static_cast<double>(sum));
    }
    return QJSPrimitiveValue(lhs.toDouble() + rhs.toDouble());
}

QJSPrimitiveValue operator-(const QJSPrimitiveValue &lhs, const QJSPrimitiveValue &rhs) {
    if (lhs.isIntegral() && rhs.isIntegral())
        return fromNumber(static_cast<double>(qint64(lhs.toInteger()) - qint64(rhs.toInteger())));
    return QJSPrimitiveValue(lhs.toDouble() - rhs.toDouble());
}

QJSPrimitiveValue operator*(const QJSPrimitiveValue &lhs, const QJSPrimitiveValue &rhs) {
    if (lhs.isIntegral() && rhs.isIntegral()) {
        const qint64 product = qint64(lhs.toInteger()) * qint64(rhs.toInteger());
        // 0 times a negative number is -0, which is not an integer.
        if (product != 0 || (lhs.toInteger() >= 0 && rhs.toInteger() >= 0))
            return fromNumber(static_cast<double>(product));
    }
    return QJSPrimitiveValue(lhs.toDouble() * rhs.toDouble());
}

QJSPrimitiveValue operator/(const QJSPrimitiveValue &lhs, const QJSPrimitiveValue &rhs) {
    return QJSPrimitiveValue(lhs.toDouble() / rhs.toDouble());
}

QJSPrimitiveValue operator%(const QJSPrimitiveValue &lhs, const QJSPrimitiveValue &rhs) {
    if (lhs.isIntegral() && rhs.isIntegral()) {
        const int a = lhs.toInteger();
        const int b = rhs.toInteger();
        if (b != 0 && !(a == std::numeric_limits<int>::min() && b == -1) && !(a < 0 && a % b == 0))
            return QJSPrimitiveValue(a % b);
    }
    return QJSPrimitiveValue(std::fmod(lhs.toDouble(), rhs.toDouble()));
}

namespace {

// -1 if a < b, 1 if a > b, 0 if equal, 2 if unordered (NaN), as JavaScript's relational comparison sees them.
int compare(const QJSPrimitiveValue &a, const QJSPrimitiveValue &b) {
    if (a.type() == QJSPrimitiveValue::String && b.type() == QJSPrimitiveValue::String) {
        const int c = a.toString().compare(b.toString());
        return c < 0 ? -1 : (c > 0 ? 1 : 0);
    }
    const double x = a.toDouble();
    const double y = b.toDouble();
    if (std::isnan(x) || std::isnan(y))
        return 2;
    return x < y ? -1 : (x > y ? 1 : 0);
}

} // namespace

bool operator<(const QJSPrimitiveValue &lhs, const QJSPrimitiveValue &rhs) { return compare(lhs, rhs) == -1; }

bool operator>(const QJSPrimitiveValue &lhs, const QJSPrimitiveValue &rhs) { return compare(lhs, rhs) == 1; }

bool operator<=(const QJSPrimitiveValue &lhs, const QJSPrimitiveValue &rhs) {
    const int c = compare(lhs, rhs);
    return c == -1 || c == 0;
}

bool operator>=(const QJSPrimitiveValue &lhs, const QJSPrimitiveValue &rhs) {
    const int c = compare(lhs, rhs);
    return c == 1 || c == 0;
}
