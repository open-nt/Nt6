// MIT License - see LICENSE
//
// What the generated classes of the well-known types do not generate: the special JSON forms of the proto3 mapping
// (Timestamp, Duration, FieldMask, Struct, Value, ListValue and the wrappers) and the conversions of Timestamp and
// Duration to the time types of Nt Core. The classes are generated (see tools/ntprotobufgen/wellknown.h), so ndoc does
// not see them; doc/protobuf.h describes them.
#include <QtProtobufWellKnownTypes/duration.qpb.h>
#include <QtProtobufWellKnownTypes/field_mask.qpb.h>
#include <QtProtobufWellKnownTypes/struct.qpb.h>
#include <QtProtobufWellKnownTypes/timestamp.qpb.h>
#include <QtProtobufWellKnownTypes/wrappers.qpb.h>

#include <QtCore/qjsonarray.h>
#include <QtCore/qjsonobject.h>
#include <QtCore/qjsonvalue.h>
#include <QtProtobuf/qprotobufcodec_p.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <limits>

namespace {

// The seconds of 0001-01-01T00:00:00Z and 9999-12-31T23:59:59Z, the range of a Timestamp.
constexpr qint64 kMinTimestamp = -62135596800LL;
constexpr qint64 kMaxTimestamp = 253402300799LL;
// About 10,000 years, the range of a Duration.
constexpr qint64 kMaxDuration = 315576000000LL;

// The days from 1970-01-01 to the given date of the proleptic Gregorian calendar.
qint64 daysFromCivil(qint64 year, int month, int day) {
    year -= month <= 2 ? 1 : 0;
    const qint64 era = (year >= 0 ? year : year - 399) / 400;
    const qint64 yearOfEra = year - era * 400;
    const qint64 dayOfYear = (153 * (month + (month > 2 ? -3 : 9)) + 2) / 5 + day - 1;
    const qint64 dayOfEra = yearOfEra * 365 + yearOfEra / 4 - yearOfEra / 100 + dayOfYear;
    return era * 146097 + dayOfEra - 719468;
}

// The inverse of daysFromCivil().
void civilFromDays(qint64 days, qint64 *year, int *month, int *day) {
    days += 719468;
    const qint64 era = (days >= 0 ? days : days - 146096) / 146097;
    const qint64 dayOfEra = days - era * 146097;
    const qint64 yearOfEra = (dayOfEra - dayOfEra / 1460 + dayOfEra / 36524 - dayOfEra / 146096) / 365;
    const qint64 dayOfYear = dayOfEra - (365 * yearOfEra + yearOfEra / 4 - yearOfEra / 100);
    const qint64 mp = (5 * dayOfYear + 2) / 153;
    *day = int(dayOfYear - (153 * mp + 2) / 5 + 1);
    *month = int(mp < 10 ? mp + 3 : mp - 9);
    *year = yearOfEra + era * 400 + (*month <= 2 ? 1 : 0);
}

// The fraction of a second in nanos as JSON writes it: nothing, or 3, 6 or 9 digits after a point.
QString fraction(qint32 nanos) {
    if (nanos == 0)
        return QString();
    char buffer[16];
    if (nanos % 1000000 == 0)
        std::snprintf(buffer, sizeof buffer, ".%03d", nanos / 1000000);
    else if (nanos % 1000 == 0)
        std::snprintf(buffer, sizeof buffer, ".%06d", nanos / 1000);
    else
        std::snprintf(buffer, sizeof buffer, ".%09d", nanos);
    return QString::fromLatin1(buffer);
}

// Reads the digits at text[*pos] (at least one, at most nine) as a fraction of a second in nanos.
bool readFraction(const QString &text, qsizetype *pos, qint32 *nanos) {
    qint32 value = 0;
    int digits = 0;
    while (*pos < text.size() && text.at(*pos).isDigit()) {
        if (++digits > 9)
            return false;
        value = value * 10 + text.at(*pos).digitValue();
        ++*pos;
    }
    if (digits == 0)
        return false;
    for (int i = digits; i < 9; ++i)
        value *= 10;
    *nanos = value;
    return true;
}

// Reads exactly count digits at text[*pos].
bool readNumber(const QString &text, qsizetype *pos, int count, int *out) {
    int value = 0;
    for (int i = 0; i < count; ++i, ++*pos) {
        if (*pos >= text.size() || !text.at(*pos).isDigit())
            return false;
        value = value * 10 + text.at(*pos).digitValue();
    }
    *out = value;
    return true;
}

bool expectChar(const QString &text, qsizetype *pos, char c) {
    if (*pos >= text.size() || text.at(*pos) != QLatin1Char(c))
        return false;
    ++*pos;
    return true;
}

bool fail(QString *error, const char *message) {
    *error = QString::fromLatin1(message);
    return false;
}

// A field path in snake_case to lowerCamelCase, and back; false if the path has no form in the other.
bool pathToJson(const QString &path, QString *out) {
    QString result;
    bool upper = false;
    for (const QChar c : path) {
        if (c.isUpper())
            return false; // would not come back
        if (c == QLatin1Char('_')) {
            if (upper)
                return false;
            upper = true;
            continue;
        }
        if (upper && !c.isLower())
            return false;
        result += upper ? c.toUpper() : c;
        upper = false;
    }
    if (upper)
        return false;
    *out = result;
    return true;
}

QString pathFromJson(const QString &path) {
    QString result;
    for (const QChar c : path) {
        if (c.isUpper()) {
            result += QLatin1Char('_');
            result += c.toLower();
        } else {
            result += c;
        }
    }
    return result;
}

} // namespace

namespace google::protobuf {

// --- Timestamp -------------------------------------------------------------------------------------------------------

/*
    Returns the timestamp of \a dateTime, to the millisecond.

    \sa toDateTime()
*/
Timestamp Timestamp::fromDateTime(const QDateTime &dateTime) {
    const qint64 msecs = dateTime.toMSecsSinceEpoch();
    qint64 seconds = msecs / 1000;
    qint64 millis = msecs % 1000;
    if (millis < 0) {
        millis += 1000;
        --seconds;
    }
    Timestamp stamp;
    stamp.setSeconds(seconds);
    stamp.setNanos(qint32(millis * 1000000));
    return stamp;
}

/*
    Returns the timestamp as a QDateTime in UTC, to the millisecond.

    \sa fromDateTime()
*/
QDateTime Timestamp::toDateTime() const {
    return QDateTime::fromMSecsSinceEpoch(seconds() * 1000 + nanos() / 1000000, Qt::UTC);
}

bool Timestamp::ntToJsonValue(QJsonValue *value) const {
    const qint64 seconds = std::clamp(qint64(this->seconds()), kMinTimestamp, kMaxTimestamp);
    const qint32 nanos = std::clamp(qint32(this->nanos()), 0, 999999999);
    qint64 days = seconds / 86400;
    qint64 rest = seconds % 86400;
    if (rest < 0) {
        rest += 86400;
        --days;
    }
    qint64 year = 0;
    int month = 0;
    int day = 0;
    civilFromDays(days, &year, &month, &day);
    char buffer[64];
    std::snprintf(buffer, sizeof buffer, "%04lld-%02d-%02dT%02d:%02d:%02d", static_cast<long long>(year), month, day,
                  int(rest / 3600), int(rest / 60 % 60), int(rest % 60));
    *value = QJsonValue(QString::fromLatin1(buffer) + fraction(nanos) + QLatin1Char('Z'));
    return true;
}

bool Timestamp::ntFromJsonValue(const QJsonValue &value, QString *error, bool *handled) {
    *handled = true;
    if (!value.isString())
        return fail(error, "a google.protobuf.Timestamp must be a string");
    const QString text = value.toString();
    qsizetype pos = 0;
    int year = 0;
    int month = 0;
    int day = 0;
    int hour = 0;
    int minute = 0;
    int second = 0;
    if (!readNumber(text, &pos, 4, &year) || !expectChar(text, &pos, '-') || !readNumber(text, &pos, 2, &month) ||
        !expectChar(text, &pos, '-') || !readNumber(text, &pos, 2, &day) ||
        !(expectChar(text, &pos, 'T') || expectChar(text, &pos, 't')) || !readNumber(text, &pos, 2, &hour) ||
        !expectChar(text, &pos, ':') || !readNumber(text, &pos, 2, &minute) || !expectChar(text, &pos, ':') ||
        !readNumber(text, &pos, 2, &second))
        return fail(error, "a google.protobuf.Timestamp must be in the form 1970-01-01T00:00:00Z");
    qint32 nanos = 0;
    if (pos < text.size() && text.at(pos) == QLatin1Char('.')) {
        ++pos;
        if (!readFraction(text, &pos, &nanos))
            return fail(error, "a google.protobuf.Timestamp has an invalid fraction of a second");
    }
    qint64 offset = 0;
    if (expectChar(text, &pos, 'Z') || expectChar(text, &pos, 'z')) {
        // UTC
    } else if (pos < text.size() && (text.at(pos) == QLatin1Char('+') || text.at(pos) == QLatin1Char('-'))) {
        const bool negative = text.at(pos) == QLatin1Char('-');
        ++pos;
        int offsetHours = 0;
        int offsetMinutes = 0;
        if (!readNumber(text, &pos, 2, &offsetHours) || !expectChar(text, &pos, ':') ||
            !readNumber(text, &pos, 2, &offsetMinutes) || offsetHours > 23 || offsetMinutes > 59)
            return fail(error, "a google.protobuf.Timestamp has an invalid offset");
        offset = (offsetHours * 3600 + offsetMinutes * 60) * (negative ? -1 : 1);
    } else {
        return fail(error, "a google.protobuf.Timestamp needs Z or an offset");
    }
    if (pos != text.size())
        return fail(error, "a google.protobuf.Timestamp has text after its end");
    static const int daysInMonth[] = {31, 29, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    const bool leap = (year % 4 == 0 && year % 100 != 0) || year % 400 == 0;
    if (year < 1 || month < 1 || month > 12 || day < 1 || day > daysInMonth[month - 1] ||
        (month == 2 && day == 29 && !leap) || hour > 23 || minute > 59 || second > 59)
        return fail(error, "a google.protobuf.Timestamp is not a valid date and time");
    const qint64 seconds = daysFromCivil(year, month, day) * 86400 + hour * 3600 + minute * 60 + second - offset;
    if (seconds < kMinTimestamp || seconds > kMaxTimestamp)
        return fail(error, "a google.protobuf.Timestamp is out of range");
    setSeconds(seconds);
    setNanos(nanos);
    return true;
}

// --- Duration --------------------------------------------------------------------------------------------------------

/*
    Returns the duration of \a duration.

    \sa toChronoDuration()
*/
Duration Duration::fromChronoDuration(std::chrono::nanoseconds duration) {
    const qint64 count = qint64(duration.count());
    Duration result;
    result.setSeconds(count / 1000000000);
    result.setNanos(qint32(count % 1000000000)); // the same sign as the seconds, as the type asks
    return result;
}

/*
    Returns the duration in nanoseconds. A duration longer than about 292 years does not fit and is
    clamped.

    \sa fromChronoDuration()
*/
std::chrono::nanoseconds Duration::toChronoDuration() const {
    constexpr qint64 limit = std::numeric_limits<qint64>::max() / 1000000000 - 1;
    const qint64 s = std::clamp(qint64(seconds()), -limit, limit);
    return std::chrono::nanoseconds(s * 1000000000 + nanos());
}

bool Duration::ntToJsonValue(QJsonValue *value) const {
    const qint64 seconds = std::clamp(qint64(this->seconds()), -kMaxDuration, kMaxDuration);
    const qint32 nanos = std::clamp(qint32(this->nanos()), -999999999, 999999999);
    const bool negative = seconds < 0 || nanos < 0;
    const quint64 whole = seconds < 0 ? quint64(-seconds) : quint64(seconds);
    QString text = negative ? QStringLiteral("-") : QString();
    text += QString::number(whole) + fraction(nanos < 0 ? -nanos : nanos) + QLatin1Char('s');
    *value = QJsonValue(text);
    return true;
}

bool Duration::ntFromJsonValue(const QJsonValue &value, QString *error, bool *handled) {
    *handled = true;
    if (!value.isString())
        return fail(error, "a google.protobuf.Duration must be a string");
    const QString text = value.toString();
    qsizetype pos = 0;
    const bool negative = expectChar(text, &pos, '-');
    qint64 seconds = 0;
    const qsizetype start = pos;
    while (pos < text.size() && text.at(pos).isDigit()) {
        seconds = seconds * 10 + text.at(pos).digitValue();
        if (seconds > kMaxDuration)
            return fail(error, "a google.protobuf.Duration is out of range");
        ++pos;
    }
    if (pos == start)
        return fail(error, "a google.protobuf.Duration must be in the form 1.5s");
    qint32 nanos = 0;
    if (expectChar(text, &pos, '.') && !readFraction(text, &pos, &nanos))
        return fail(error, "a google.protobuf.Duration has an invalid fraction of a second");
    if (!expectChar(text, &pos, 's') || pos != text.size())
        return fail(error, "a google.protobuf.Duration must end in s");
    setSeconds(negative ? -seconds : seconds);
    setNanos(negative ? -nanos : nanos);
    return true;
}

// --- FieldMask -------------------------------------------------------------------------------------------------------

bool FieldMask::ntToJsonValue(QJsonValue *value) const {
    QStringList parts;
    for (const QString &path : paths()) {
        QString json;
        if (!pathToJson(path, &json))
            json = path; // has no lowerCamelCase form; written as it is
        parts.append(json);
    }
    *value = QJsonValue(parts.join(QLatin1Char(',')));
    return true;
}

bool FieldMask::ntFromJsonValue(const QJsonValue &value, QString *error, bool *handled) {
    *handled = true;
    if (!value.isString())
        return fail(error, "a google.protobuf.FieldMask must be a string");
    QList<QString> paths;
    const QString text = value.toString();
    if (!text.isEmpty())
        for (const QString &part : text.split(QLatin1Char(',')))
            paths.append(pathFromJson(part));
    setPaths(paths);
    return true;
}

// --- Struct, Value, ListValue ----------------------------------------------------------------------------------------

bool Struct::ntToJsonValue(QJsonValue *value) const {
    QJsonObject object;
    for (auto it = fields().cbegin(); it != fields().cend(); ++it)
        object.insert(it.key(), QtProtobufPrivate::Json::fromMessage(it.value()));
    *value = object;
    return true;
}

bool Struct::ntFromJsonValue(const QJsonValue &value, QString *error, bool *handled) {
    *handled = true;
    if (!value.isObject())
        return fail(error, "a google.protobuf.Struct must be a JSON object");
    const QJsonObject object = value.toObject();
    QHash<QString, Value> map;
    for (auto it = object.begin(); it != object.end(); ++it) {
        Value item;
        if (!QtProtobufPrivate::Json::toMessage(it.value(), &item, error))
            return false;
        map.insert(it.key(), item);
    }
    setFields(std::move(map));
    return true;
}

bool Value::ntToJsonValue(QJsonValue *value) const {
    switch (kindField()) {
    case KindFields::NumberValue:
        *value = QtProtobufPrivate::Json::fromDouble(numberValue());
        break;
    case KindFields::StringValue:
        *value = QJsonValue(stringValue());
        break;
    case KindFields::BoolValue:
        *value = QJsonValue(boolValue());
        break;
    case KindFields::StructValue:
        *value = QtProtobufPrivate::Json::fromMessage(structValue());
        break;
    case KindFields::ListValue:
        *value = QtProtobufPrivate::Json::fromMessage(listValue());
        break;
    default: // NullValue, or no kind set
        *value = QJsonValue(QJsonValue::Null);
        break;
    }
    return true;
}

bool Value::ntFromJsonValue(const QJsonValue &value, QString *error, bool *handled) {
    *handled = true;
    if (value.isNull()) {
        setNullValue(NullValue::NULL_VALUE);
    } else if (value.isDouble()) {
        setNumberValue(value.toDouble());
    } else if (value.isString()) {
        setStringValue(value.toString());
    } else if (value.isBool()) {
        setBoolValue(value.toBool());
    } else if (value.isObject()) {
        Struct s;
        if (!QtProtobufPrivate::Json::toMessage(value, &s, error))
            return false;
        setStructValue(std::move(s));
    } else if (value.isArray()) {
        ListValue l;
        if (!QtProtobufPrivate::Json::toMessage(value, &l, error))
            return false;
        setListValue(std::move(l));
    } else {
        return fail(error, "a google.protobuf.Value has no value");
    }
    return true;
}

bool ListValue::ntToJsonValue(QJsonValue *value) const {
    QJsonArray array;
    for (const Value &item : values())
        array.append(QtProtobufPrivate::Json::fromMessage(item));
    *value = array;
    return true;
}

bool ListValue::ntFromJsonValue(const QJsonValue &value, QString *error, bool *handled) {
    *handled = true;
    if (!value.isArray())
        return fail(error, "a google.protobuf.ListValue must be a JSON array");
    QList<Value> list;
    for (const QJsonValue item : value.toArray()) {
        Value v;
        if (!QtProtobufPrivate::Json::toMessage(item, &v, error))
            return false;
        list.append(std::move(v));
    }
    setValues(std::move(list));
    return true;
}

// --- Wrappers --------------------------------------------------------------------------------------------------------

bool DoubleValue::ntToJsonValue(QJsonValue *json) const {
    *json = QtProtobufPrivate::Json::fromDouble(value());
    return true;
}

bool DoubleValue::ntFromJsonValue(const QJsonValue &json, QString *error, bool *handled) {
    *handled = true;
    double v = 0;
    if (!QtProtobufPrivate::Json::toDouble(json, &v))
        return fail(error, "a google.protobuf.DoubleValue must be a number");
    setValue(v);
    return true;
}

bool FloatValue::ntToJsonValue(QJsonValue *json) const {
    *json = QtProtobufPrivate::Json::fromFloat(value());
    return true;
}

bool FloatValue::ntFromJsonValue(const QJsonValue &json, QString *error, bool *handled) {
    *handled = true;
    float v = 0;
    if (!QtProtobufPrivate::Json::toFloat(json, &v))
        return fail(error, "a google.protobuf.FloatValue must be a number");
    setValue(v);
    return true;
}

bool Int64Value::ntToJsonValue(QJsonValue *json) const {
    *json = QtProtobufPrivate::Json::fromInt64(value());
    return true;
}

bool Int64Value::ntFromJsonValue(const QJsonValue &json, QString *error, bool *handled) {
    *handled = true;
    qint64 v = 0;
    if (!QtProtobufPrivate::Json::toInteger(json, &v, std::numeric_limits<qint64>::min(),
                                            std::numeric_limits<qint64>::max()))
        return fail(error, "a google.protobuf.Int64Value must be an integer");
    setValue(v);
    return true;
}

bool UInt64Value::ntToJsonValue(QJsonValue *json) const {
    *json = QtProtobufPrivate::Json::fromUInt64(value());
    return true;
}

bool UInt64Value::ntFromJsonValue(const QJsonValue &json, QString *error, bool *handled) {
    *handled = true;
    quint64 v = 0;
    if (!QtProtobufPrivate::Json::toUInt64(json, &v))
        return fail(error, "a google.protobuf.UInt64Value must be an unsigned integer");
    setValue(v);
    return true;
}

bool Int32Value::ntToJsonValue(QJsonValue *json) const {
    *json = QJsonValue(double(value()));
    return true;
}

bool Int32Value::ntFromJsonValue(const QJsonValue &json, QString *error, bool *handled) {
    *handled = true;
    qint64 v = 0;
    if (!QtProtobufPrivate::Json::toInteger(json, &v, std::numeric_limits<qint32>::min(),
                                            std::numeric_limits<qint32>::max()))
        return fail(error, "a google.protobuf.Int32Value must be a 32-bit integer");
    setValue(qint32(v));
    return true;
}

bool UInt32Value::ntToJsonValue(QJsonValue *json) const {
    *json = QJsonValue(double(value()));
    return true;
}

bool UInt32Value::ntFromJsonValue(const QJsonValue &json, QString *error, bool *handled) {
    *handled = true;
    qint64 v = 0;
    if (!QtProtobufPrivate::Json::toInteger(json, &v, 0, std::numeric_limits<quint32>::max()))
        return fail(error, "a google.protobuf.UInt32Value must be an unsigned 32-bit integer");
    setValue(quint32(v));
    return true;
}

bool BoolValue::ntToJsonValue(QJsonValue *json) const {
    *json = QJsonValue(value());
    return true;
}

bool BoolValue::ntFromJsonValue(const QJsonValue &json, QString *error, bool *handled) {
    *handled = true;
    bool v = false;
    if (!QtProtobufPrivate::Json::toBool(json, &v))
        return fail(error, "a google.protobuf.BoolValue must be true or false");
    setValue(v);
    return true;
}

bool StringValue::ntToJsonValue(QJsonValue *json) const {
    *json = QJsonValue(value());
    return true;
}

bool StringValue::ntFromJsonValue(const QJsonValue &json, QString *error, bool *handled) {
    *handled = true;
    QString v;
    if (!QtProtobufPrivate::Json::toString(json, &v))
        return fail(error, "a google.protobuf.StringValue must be a string");
    setValue(v);
    return true;
}

bool BytesValue::ntToJsonValue(QJsonValue *json) const {
    *json = QtProtobufPrivate::Json::fromBytes(value());
    return true;
}

bool BytesValue::ntFromJsonValue(const QJsonValue &json, QString *error, bool *handled) {
    *handled = true;
    QByteArray v;
    if (!QtProtobufPrivate::Json::toBytes(json, &v))
        return fail(error, "a google.protobuf.BytesValue must be a base64 string");
    setValue(v);
    return true;
}

} // namespace google::protobuf
