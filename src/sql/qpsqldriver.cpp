// MIT License - see LICENSE
#include "qpsqldriver_p.h"

#include <QtCore/qdatetime.h>
#include <QtCore/qmetatype.h>
#include <QtCore/quuid.h>
#include <QtSql/qsqlfield.h>
#include <QtSql/qsqlindex.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <limits>
#include <memory>
#include <string>
#include <utility>

namespace {

// The object ids of the built-in types of PostgreSQL that the driver tells apart (pg_type.dat).
constexpr Oid kBool = 16;
constexpr Oid kBytea = 17;
constexpr Oid kInt8 = 20;
constexpr Oid kInt2 = 21;
constexpr Oid kInt4 = 23;
constexpr Oid kOid = 26;
constexpr Oid kFloat4 = 700;
constexpr Oid kFloat8 = 701;
constexpr Oid kBpchar = 1042;
constexpr Oid kVarchar = 1043;
constexpr Oid kDate = 1082;
constexpr Oid kTime = 1083;
constexpr Oid kTimestamp = 1114;
constexpr Oid kTimestamptz = 1184;
constexpr Oid kTimetz = 1266;
constexpr Oid kNumeric = 1700;

QString fromUtf8(const char *text) { return text ? QString::fromUtf8(text) : QString(); }

QByteArray trimmedMessage(const char *text) {
    QByteArray message = text ? QByteArray(text) : QByteArray();
    while (!message.isEmpty() && (message.back() == '\n' || message.back() == '\r'))
        message.chop(1);
    return message;
}

// The error of a result, or, if there is none, of the connection. The native error code is the SQLSTATE.
QSqlError makeError(PGconn *conn, PGresult *res, const QString &what, QSqlError::ErrorType type) {
    QString text;
    QString code;
    if (res) {
        text = QString::fromUtf8(trimmedMessage(PQresultErrorMessage(res)));
        code = fromUtf8(PQresultErrorField(res, PG_DIAG_SQLSTATE));
    }
    if (text.isEmpty())
        text =
            conn ? QString::fromUtf8(trimmedMessage(PQerrorMessage(conn))) : QStringLiteral("The database is not open");
    if (conn && PQstatus(conn) == CONNECTION_BAD && type == QSqlError::StatementError)
        type = QSqlError::ConnectionError;
    return QSqlError(what, text, type, code);
}

// The type that a column of the type with the object id oid is read as. The policy tells what NUMERIC is.
QMetaType typeOfOid(Oid oid, QSql::NumericalPrecisionPolicy policy) {
    switch (oid) {
    case kBool:
        return QMetaType(QMetaType::Bool);
    case kBytea:
        return QMetaType(QMetaType::QByteArray);
    case kInt2:
    case kInt4:
        return QMetaType(QMetaType::Int);
    case kInt8:
        return QMetaType(QMetaType::LongLong);
    case kOid:
        return QMetaType(QMetaType::UInt);
    case kFloat4:
    case kFloat8:
        return QMetaType(QMetaType::Double);
    case kNumeric:
        switch (policy) {
        case QSql::LowPrecisionInt32:
            return QMetaType(QMetaType::Int);
        case QSql::LowPrecisionInt64:
            return QMetaType(QMetaType::LongLong);
        case QSql::LowPrecisionDouble:
            return QMetaType(QMetaType::Double);
        case QSql::HighPrecision:
            return QMetaType(QMetaType::QString);
        }
        return QMetaType(QMetaType::QString);
    case kDate:
        return QMetaType(QMetaType::QDate);
    case kTime:
    case kTimetz:
        return QMetaType(QMetaType::QTime);
    case kTimestamp:
    case kTimestamptz:
        return QMetaType(QMetaType::QDateTime);
    default:
        return QMetaType(QMetaType::QString);
    }
}

// The seconds that "+01", "-03:30" or "+05:30:15" stands for. Returns false if the text is not an offset.
bool parseOffset(const QByteArray &text, int &seconds) {
    if (text.size() < 2 || (text.at(0) != '+' && text.at(0) != '-'))
        return false;
    int parts[3] = {0, 0, 0};
    int n = 0;
    const QList<QByteArray> fields = text.mid(1).split(':');
    if (fields.size() > 3)
        return false;
    for (const QByteArray &field : fields) {
        bool ok = false;
        const int value = field.toInt(&ok);
        if (!ok || value < 0)
            return false;
        if (n >= 3)
            return false;
        parts[n++] = value;
    }
    const int total = parts[0] * 3600 + parts[1] * 60 + parts[2];
    seconds = text.at(0) == '-' ? -total : total;
    return true;
}

// "12:34:56.789012" (and a time zone after it, which is split off first) as a QTime, to milliseconds.
QTime parseTime(const QByteArray &text) {
    const QList<QByteArray> hms = text.split(':');
    if (hms.size() != 3)
        return QTime();
    bool okH = false;
    bool okM = false;
    const int h = hms.at(0).toInt(&okH);
    const int m = hms.at(1).toInt(&okM);
    const qsizetype dot = hms.at(2).indexOf('.');
    bool okS = false;
    const int s = (dot < 0 ? hms.at(2) : hms.at(2).left(dot)).toInt(&okS);
    int ms = 0;
    if (dot >= 0) {
        QByteArray fraction = hms.at(2).mid(dot + 1).left(3);
        while (fraction.size() < 3)
            fraction.append('0');
        ms = fraction.toInt();
    }
    if (!okH || !okM || !okS)
        return QTime();
    if (h == 24) // "24:00:00" is the end of the day, which QTime does not have
        return QTime();
    return QTime(h, m, s, ms);
}

// Splits "12:00:00+01" into its time and its offset. A time without offset has an offset of 0 and the flag clear.
QByteArray splitOffset(const QByteArray &text, int &offset, bool &hasOffset) {
    offset = 0;
    hasOffset = false;
    const qsizetype at = std::max(text.indexOf('+'), text.indexOf('-'));
    if (at < 0)
        return text;
    if (parseOffset(text.mid(at), offset))
        hasOffset = true;
    return text.left(at);
}

QVariant parseDateTime(const QByteArray &text, bool withZone) {
    const qsizetype space = text.indexOf(' ');
    if (space < 0 || text.endsWith("BC"))
        return QVariant(QMetaType(QMetaType::QDateTime)); // infinity, -infinity or a date before the year 1
    const QDate date = QDate::fromString(QString::fromLatin1(text.left(space)), Qt::ISODate);
    int offset = 0;
    bool hasOffset = false;
    const QTime time = parseTime(splitOffset(text.mid(space + 1), offset, hasOffset));
    if (!date.isValid() || !time.isValid())
        return QVariant(QMetaType(QMetaType::QDateTime));
    if (withZone)
        return QVariant(QDateTime(date, time, Qt::OffsetFromUTC, offset).toUTC());
    return QVariant(QDateTime(date, time));
}

QVariant parseNumber(const QByteArray &text, QSql::NumericalPrecisionPolicy policy) {
    switch (policy) {
    case QSql::LowPrecisionInt32: {
        bool ok = false;
        const int n = text.toInt(&ok);
        return ok ? QVariant(n) : QVariant(static_cast<int>(text.toDouble()));
    }
    case QSql::LowPrecisionInt64: {
        bool ok = false;
        const qlonglong n = text.toLongLong(&ok);
        return ok ? QVariant(n) : QVariant(static_cast<qlonglong>(text.toDouble()));
    }
    case QSql::LowPrecisionDouble:
        return QVariant(text.toDouble());
    case QSql::HighPrecision:
        break;
    }
    return QVariant(QString::fromLatin1(text));
}

double parseDouble(const QByteArray &text) {
    if (text == "Infinity")
        return std::numeric_limits<double>::infinity();
    if (text == "-Infinity")
        return -std::numeric_limits<double>::infinity();
    if (text == "NaN")
        return std::numeric_limits<double>::quiet_NaN();
    return text.toDouble();
}

// The value of one field of a result, in the type that typeOfOid() names for the column.
QVariant valueOf(PGresult *res, int row, int column, QSql::NumericalPrecisionPolicy policy) {
    const Oid oid = PQftype(res, column);
    if (PQgetisnull(res, row, column))
        return QVariant(typeOfOid(oid, policy));
    const char *raw = PQgetvalue(res, row, column);
    const QByteArray text(raw, PQgetlength(res, row, column));
    switch (oid) {
    case kBool:
        return QVariant(text == "t");
    case kBytea: {
        size_t length = 0;
        unsigned char *bytes = PQunescapeBytea(reinterpret_cast<const unsigned char *>(raw), &length);
        if (!bytes)
            return QVariant(QByteArray());
        QByteArray value(reinterpret_cast<const char *>(bytes), static_cast<qsizetype>(length));
        PQfreemem(bytes);
        return QVariant(value.isNull() ? QByteArray("", 0) : value);
    }
    case kInt2:
    case kInt4:
        return QVariant(text.toInt());
    case kInt8:
        return QVariant(text.toLongLong());
    case kOid:
        return QVariant(text.toUInt());
    case kFloat4:
    case kFloat8:
        return QVariant(parseDouble(text));
    case kNumeric:
        if (text == "NaN" || text == "Infinity" || text == "-Infinity")
            return policy == QSql::HighPrecision ? QVariant(QString::fromLatin1(text)) : QVariant(parseDouble(text));
        return parseNumber(text, policy);
    case kDate: {
        const QDate date = text.endsWith("BC") ? QDate() : QDate::fromString(QString::fromLatin1(text), Qt::ISODate);
        return date.isValid() ? QVariant(date) : QVariant(QMetaType(QMetaType::QDate));
    }
    case kTime:
    case kTimetz: {
        int offset = 0;
        bool hasOffset = false;
        const QTime time = parseTime(splitOffset(text, offset, hasOffset));
        return time.isValid() ? QVariant(time) : QVariant(QMetaType(QMetaType::QTime));
    }
    case kTimestamp:
        return parseDateTime(text, false);
    case kTimestamptz:
        return parseDateTime(text, true);
    default:
        return QVariant(QString::fromUtf8(text));
    }
}

// The text of a bound value, which the server reads as the type that the statement wants there.
QByteArray textOf(const QVariant &value) {
    switch (value.typeId()) {
    case QMetaType::Bool:
        return value.toBool() ? "true" : "false";
    case QMetaType::Int:
    case QMetaType::UInt:
    case QMetaType::Short:
    case QMetaType::UShort:
    case QMetaType::Char:
    case QMetaType::SChar:
    case QMetaType::UChar:
    case QMetaType::Long:
    case QMetaType::LongLong:
        return QByteArray::number(value.toLongLong());
    case QMetaType::ULong:
    case QMetaType::ULongLong:
        return QByteArray::number(value.toULongLong());
    case QMetaType::Double:
    case QMetaType::Float: {
        const double d = value.toDouble();
        if (std::isnan(d))
            return "NaN";
        if (std::isinf(d))
            return d < 0 ? "-Infinity" : "Infinity";
        return QByteArray::number(d, 'g', 17);
    }
    case QMetaType::QByteArray:
        return "\\x" + value.toByteArray().toHex();
    case QMetaType::QDate:
        return value.toDate().toString(Qt::ISODate).toUtf8();
    case QMetaType::QTime:
        return value.toTime().toString(QStringLiteral("hh:mm:ss.zzz")).toUtf8();
    case QMetaType::QDateTime: {
        const QDateTime dt = value.toDateTime();
        QString text =
            dt.date().toString(Qt::ISODate) + QChar(' ') + dt.time().toString(QStringLiteral("hh:mm:ss.zzz"));
        if (dt.timeSpec() != Qt::LocalTime) { // a local time is sent without zone: the server decides what it means
            const int offset = dt.offsetFromUtc();
            const int a = offset < 0 ? -offset : offset;
            text += QString::asprintf("%c%02d:%02d:%02d", offset < 0 ? '-' : '+', a / 3600, (a / 60) % 60, a % 60);
        }
        return text.toUtf8();
    }
    case QMetaType::QUuid:
        return value.toUuid().toString(QUuid::WithoutBraces).toUtf8();
    default:
        return value.toString().toUtf8();
    }
}

// The statement with $1, $2 ... for its ? placeholders, which the base class has already found outside text; those
// inside of quotes, comments and dollar-quoted text stay. Returns the number of placeholders in count.
QByteArray numberPlaceholders(const QByteArray &sql, int &count) {
    QByteArray out;
    out.reserve(sql.size() + 16);
    count = 0;
    const qsizetype n = sql.size();
    const auto isIdentifier = [](char c) {
        return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' ||
               static_cast<unsigned char>(c) >= 0x80;
    };
    qsizetype i = 0;
    while (i < n) {
        const char c = sql.at(i);
        if (c == '\'') {
            // E'...' reads a backslash as an escape; other text does not.
            const bool escapes =
                i > 0 && (sql.at(i - 1) == 'E' || sql.at(i - 1) == 'e') && (i < 2 || !isIdentifier(sql.at(i - 2)));
            out.append(c);
            ++i;
            while (i < n) {
                const char d = sql.at(i);
                out.append(d);
                ++i;
                if (escapes && d == '\\' && i < n) {
                    out.append(sql.at(i));
                    ++i;
                } else if (d == '\'') {
                    if (i < n && sql.at(i) == '\'') {
                        out.append('\'');
                        ++i;
                    } else {
                        break;
                    }
                }
            }
        } else if (c == '"') {
            out.append(c);
            ++i;
            while (i < n) {
                const char d = sql.at(i);
                out.append(d);
                ++i;
                if (d == '"') {
                    if (i < n && sql.at(i) == '"') {
                        out.append('"');
                        ++i;
                    } else {
                        break;
                    }
                }
            }
        } else if (c == '-' && i + 1 < n && sql.at(i + 1) == '-') {
            while (i < n && sql.at(i) != '\n') {
                out.append(sql.at(i));
                ++i;
            }
        } else if (c == '/' && i + 1 < n && sql.at(i + 1) == '*') {
            int depth = 0; // comments nest in PostgreSQL
            while (i < n) {
                if (sql.at(i) == '/' && i + 1 < n && sql.at(i + 1) == '*') {
                    ++depth;
                    out.append("/*");
                    i += 2;
                } else if (sql.at(i) == '*' && i + 1 < n && sql.at(i + 1) == '/') {
                    --depth;
                    out.append("*/");
                    i += 2;
                    if (depth == 0)
                        break;
                } else {
                    out.append(sql.at(i));
                    ++i;
                }
            }
        } else if (c == '$' && (i == 0 || !isIdentifier(sql.at(i - 1)))) {
            // $tag$ ... $tag$ (the tag may be empty, and does not start with a digit); $1 is a parameter.
            qsizetype j = i + 1;
            if (j < n && !(sql.at(j) >= '0' && sql.at(j) <= '9')) {
                while (j < n && isIdentifier(sql.at(j)))
                    ++j;
            }
            if (j < n && sql.at(j) == '$' && !(i + 1 < n && sql.at(i + 1) >= '0' && sql.at(i + 1) <= '9')) {
                const QByteArray tag = sql.mid(i, j - i + 1);
                const qsizetype end = sql.indexOf(tag, j + 1);
                const qsizetype stop = end < 0 ? n : end + tag.size();
                out.append(sql.mid(i, stop - i));
                i = stop;
            } else {
                out.append(c);
                ++i;
            }
        } else if (c == '?') {
            out.append('$');
            out.append(QByteArray::number(++count));
            ++i;
        } else {
            out.append(c);
            ++i;
        }
    }
    return out;
}

// What the connection options may be: the keywords of libpq, which it tells.
bool isConnectKeyword(const std::string &name) {
    PQconninfoOption *defaults = PQconndefaults();
    if (!defaults)
        return false;
    bool known = false;
    for (const PQconninfoOption *o = defaults; o->keyword; ++o) {
        if (name == o->keyword) {
            known = true;
            break;
        }
    }
    PQconninfoFree(defaults);
    return known;
}

// An identifier, with a quote inside of it doubled.
QString quoted(const QString &name) {
    QString escaped = name;
    escaped.replace(QStringLiteral("\""), QStringLiteral("\"\""));
    return QChar('"') + escaped + QChar('"');
}

// Runs a statement that takes text parameters and returns its rows as text; returns false if it failed.
bool queryRows(PGconn *conn, const char *sql, const QList<QByteArray> &params, std::vector<QStringList> &rows) {
    if (!conn)
        return false;
    std::vector<const char *> values;
    values.reserve(static_cast<std::size_t>(params.size()));
    for (const QByteArray &p : params)
        values.push_back(p.constData());
    PGresult *res =
        PQexecParams(conn, sql, static_cast<int>(values.size()), nullptr, values.data(), nullptr, nullptr, 0);
    const bool ok = PQresultStatus(res) == PGRES_TUPLES_OK;
    if (ok) {
        const int count = PQntuples(res);
        const int columns = PQnfields(res);
        for (int r = 0; r < count; ++r) {
            QStringList row;
            for (int c = 0; c < columns; ++c)
                row.append(PQgetisnull(res, r, c) ? QString() : fromUtf8(PQgetvalue(res, r, c)));
            rows.push_back(row);
        }
    }
    PQclear(res);
    return ok;
}

} // namespace

QPSQLDriver::QPSQLDriver(QObject *parent) : QSqlDriver(parent), m_connection(std::make_shared<QPSQLConnection>()) {
    m_connection->driver = this;
    setDbmsType(PostgreSQL);
}

QPSQLDriver::~QPSQLDriver() {
    QPSQLDriver::close();
    m_connection->driver = nullptr;
}

bool QPSQLDriver::hasFeature(DriverFeature f) const {
    switch (f) {
    case BLOB:
    case Transactions:
    case Unicode:
    case LastInsertId:
    case PreparedQueries:
    case PositionalPlaceholders:
    case QuerySize:
    case LowPrecisionNumbers:
    case EventNotifications:
    case CancelQuery:
        return true;
    case NamedPlaceholders:
    case BatchOperations:
    case SimpleLocking:
    case FinishQuery:
    case MultipleResultSets:
        return false;
    }
    return false;
}

bool QPSQLDriver::open(const QString &db, const QString &user, const QString &password, const QString &host, int port,
                       const QString &connOpts) {
    if (isOpen())
        close();

    std::vector<std::string> keys;
    std::vector<std::string> values;
    const auto add = [&keys, &values](const char *key, const QString &value) {
        keys.emplace_back(key);
        values.emplace_back(value.toUtf8().constData());
    };
    // The options first, so that the database, user, password, host and port that were set win over them.
    for (const QString &part : connOpts.split(QChar(';'))) {
        const QString option = part.trimmed();
        if (option.isEmpty())
            continue;
        const qsizetype eq = option.indexOf(QChar('='));
        QString name = (eq < 0 ? option : option.left(eq)).trimmed();
        QString value = eq < 0 ? QString() : option.mid(eq + 1).trimmed();
        if (name == QStringLiteral("requiressl")) { // the old spelling of sslmode=require
            if (value != QStringLiteral("1"))
                continue;
            name = QStringLiteral("sslmode");
            value = QStringLiteral("require");
        }
        if (!isConnectKeyword(name.toUtf8().constData())) {
            setLastError(QSqlError(QStringLiteral("Could not connect to server"),
                                   QStringLiteral("Unknown connection option: ") + name, QSqlError::ConnectionError));
            setOpenError(true);
            return false;
        }
        keys.emplace_back(name.toUtf8().constData());
        values.emplace_back(value.toUtf8().constData());
    }
    if (!db.isEmpty())
        add("dbname", db);
    if (!user.isEmpty())
        add("user", user);
    if (!password.isEmpty())
        add("password", password);
    if (!host.isEmpty())
        add("host", host);
    if (port > 0)
        add("port", QString::number(port));
    add("client_encoding", QStringLiteral("UTF8"));
    std::vector<const char *> k;
    std::vector<const char *> v;
    for (std::size_t i = 0; i < keys.size(); ++i) {
        k.push_back(keys[i].c_str());
        v.push_back(values[i].c_str());
    }
    k.push_back(nullptr);
    v.push_back(nullptr);

    PGconn *conn = PQconnectdbParams(k.data(), v.data(), 0);
    if (!conn || PQstatus(conn) != CONNECTION_OK) {
        setLastError(
            makeError(conn, nullptr, QStringLiteral("Could not connect to server"), QSqlError::ConnectionError));
        setOpenError(true);
        if (conn)
            PQfinish(conn);
        return false;
    }
    m_connection->conn = conn;
    // Dates and times are read as text in the ISO style; the session decides otherwise.
    PGresult *res = PQexec(conn, "SET DATESTYLE TO ISO");
    PQclear(res);
    setLastError(QSqlError());
    setOpen(true);
    setOpenError(false);
    for (const QString &name : std::as_const(m_notifications))
        PQclear(PQexec(conn, ("LISTEN " + quoted(name)).toUtf8().constData()));
    if (!m_notifications.isEmpty())
        startListening();
    return true;
}

void QPSQLDriver::close() {
    const std::vector<QPSQLResult *> results = m_connection->results;
    for (QPSQLResult *result : results)
        result->finalize(false);
    m_notifier.reset();
    if (m_connection->conn) {
        PQfinish(m_connection->conn);
        m_connection->conn = nullptr;
    }
    setOpen(false);
    setOpenError(false);
}

QSqlResult *QPSQLDriver::createResult() const { return new QPSQLResult(this, m_connection); }

QVariant QPSQLDriver::handle() const {
    return m_connection->conn ? QVariant::fromValue(m_connection->conn) : QVariant();
}

bool QPSQLDriver::cancelQuery() {
    if (!m_connection->conn)
        return false;
    PGcancel *cancel = PQgetCancel(m_connection->conn);
    if (!cancel)
        return false;
    char message[256] = {};
    const bool ok = PQcancel(cancel, message, sizeof message) != 0;
    PQfreeCancel(cancel);
    return ok;
}

void QPSQLDriver::startListening() {
    if (m_notifier || !m_connection->conn)
        return;
    const int socket = PQsocket(m_connection->conn);
    if (socket < 0)
        return;
    m_notifier = std::make_unique<QSocketNotifier>(static_cast<qintptr>(socket), QSocketNotifier::Read);
    QObject::connect(m_notifier.get(), &QSocketNotifier::activated, this, [this] { collectNotifications(); });
}

// A notification of NOTIFY is delivered from the event loop, not from inside the call that found it.
void QPSQLDriver::collectNotifications() {
    PGconn *conn = m_connection->conn;
    if (!conn || m_notifications.isEmpty())
        return;
    PQconsumeInput(conn);
    while (PGnotify *notice = PQnotifies(conn)) {
        const QString name = fromUtf8(notice->relname);
        const QString payload = fromUtf8(notice->extra);
        const NotificationSource source = notice->be_pid == PQbackendPID(conn) ? SelfSource : OtherSource;
        PQfreemem(notice);
        if (!m_notifications.contains(name))
            continue;
        QMetaObject::invokeMethod(
            this,
            [this, name, source, payload] {
                if (m_notifications.contains(name))
                    notification(name, source, QVariant(payload));
            },
            Qt::QueuedConnection);
    }
}

bool QPSQLDriver::subscribeToNotification(const QString &name) {
    if (!isOpen() || !m_connection->conn || name.isEmpty() || m_notifications.contains(name))
        return false;
    PGresult *res = PQexec(m_connection->conn, ("LISTEN " + quoted(name)).toUtf8().constData());
    const bool ok = PQresultStatus(res) == PGRES_COMMAND_OK;
    if (!ok)
        setLastError(
            makeError(m_connection->conn, res, QStringLiteral("Unable to subscribe"), QSqlError::StatementError));
    PQclear(res);
    if (!ok)
        return false;
    m_notifications.append(name);
    startListening();
    return true;
}

bool QPSQLDriver::unsubscribeFromNotification(const QString &name) {
    if (!isOpen() || !m_connection->conn || !m_notifications.contains(name))
        return false;
    PGresult *res = PQexec(m_connection->conn, ("UNLISTEN " + quoted(name)).toUtf8().constData());
    const bool ok = PQresultStatus(res) == PGRES_COMMAND_OK;
    if (!ok)
        setLastError(
            makeError(m_connection->conn, res, QStringLiteral("Unable to unsubscribe"), QSqlError::StatementError));
    PQclear(res);
    if (!ok)
        return false;
    m_notifications.removeAll(name);
    if (m_notifications.isEmpty())
        m_notifier.reset();
    return true;
}

QStringList QPSQLDriver::subscribedToNotifications() const { return m_notifications; }

bool QPSQLDriver::run(const char *sql, const QString &what, QSqlError::ErrorType type) {
    if (!isOpen() || !m_connection->conn)
        return false;
    PGresult *res = PQexec(m_connection->conn, sql);
    const bool ok = PQresultStatus(res) == PGRES_COMMAND_OK;
    if (!ok)
        setLastError(makeError(m_connection->conn, res, what, type));
    PQclear(res);
    return ok;
}

bool QPSQLDriver::beginTransaction() {
    return run("BEGIN", QStringLiteral("Could not begin transaction"), QSqlError::TransactionError);
}
bool QPSQLDriver::commitTransaction() {
    return run("COMMIT", QStringLiteral("Could not commit transaction"), QSqlError::TransactionError);
}
bool QPSQLDriver::rollbackTransaction() {
    return run("ROLLBACK", QStringLiteral("Could not rollback transaction"), QSqlError::TransactionError);
}

QStringList QPSQLDriver::tables(QSql::TableType type) const {
    QStringList names;
    if (!isOpen() || !m_connection->conn)
        return names;
    QStringList kinds;
    if (type & QSql::Tables)
        kinds << QStringLiteral("'r'") << QStringLiteral("'p'");
    if (type & QSql::Views)
        kinds << QStringLiteral("'v'") << QStringLiteral("'m'");
    std::vector<QStringList> rows;
    if (!kinds.isEmpty()) {
        // The tables and views that the search path finds, apart from those of the system.
        const QString sql =
            QStringLiteral("SELECT c.relname FROM pg_class c JOIN pg_namespace n ON n.oid = c.relnamespace "
                           "WHERE c.relkind IN (") +
            kinds.join(QChar(',')) +
            QStringLiteral(") AND n.nspname NOT IN ('pg_catalog', 'information_schema') AND "
                           "n.nspname NOT LIKE 'pg\\_toast%' AND pg_table_is_visible(c.oid) ORDER BY 1");
        queryRows(m_connection->conn, sql.toUtf8().constData(), {}, rows);
    }
    if (type & QSql::SystemTables) {
        queryRows(m_connection->conn,
                  "SELECT c.relname FROM pg_class c JOIN pg_namespace n ON n.oid = c.relnamespace "
                  "WHERE c.relkind IN ('r','v') AND n.nspname = 'pg_catalog' ORDER BY 1",
                  {}, rows);
    }
    for (const QStringList &row : rows)
        names.append(row.at(0));
    return names;
}

// The columns of a table, or only those of its primary key, from the catalogue.
QSqlIndex QPSQLDriver::columnsOf(const QString &tableName, bool onlyPrimaryKey) const {
    QSqlIndex index(tableName);
    if (!isOpen() || !m_connection->conn)
        return index;
    const QString escaped = escapeIdentifier(tableName, TableName);
    const QString plain = stripDelimiters(tableName, TableName);
    const QByteArray name = escaped.toUtf8();
    std::vector<QStringList> rows;
    // to_regclass() gives NULL, and not an error, for a table that is not there: an error would end a transaction.
    if (!queryRows(m_connection->conn,
                   "SELECT a.attname, a.atttypid::int8, a.attnotnull, COALESCE(pg_get_expr(d.adbin, d.adrelid), ''), "
                   "a.atttypmod, a.attidentity::text FROM pg_attribute a "
                   "LEFT JOIN pg_attrdef d ON d.adrelid = a.attrelid AND d.adnum = a.attnum "
                   "WHERE a.attrelid = to_regclass($1) AND a.attnum > 0 AND NOT a.attisdropped ORDER BY a.attnum",
                   {name}, rows))
        return index;
    QStringList keyNames;
    if (onlyPrimaryKey) {
        std::vector<QStringList> keys;
        queryRows(m_connection->conn,
                  "SELECT a.attname FROM pg_index i JOIN pg_attribute a ON a.attrelid = i.indrelid AND "
                  "a.attnum = ANY (i.indkey) WHERE i.indrelid = to_regclass($1) AND i.indisprimary "
                  "ORDER BY array_position(i.indkey::int2[], a.attnum)",
                  {name}, keys);
        for (const QStringList &k : keys)
            keyNames.append(k.at(0));
    }
    std::vector<QSqlField> fields;
    for (const QStringList &row : rows) {
        const Oid oid = static_cast<Oid>(row.at(1).toUInt());
        QSqlField field(row.at(0), typeOfOid(oid, numericalPrecisionPolicy()), plain);
        field.setRequired(row.at(2) == QStringLiteral("t"));
        const int typmod = row.at(4).toInt();
        if ((oid == kVarchar || oid == kBpchar) && typmod >= 4)
            field.setLength(typmod - 4);
        else if (oid == kNumeric && typmod >= 4) {
            field.setLength(((typmod - 4) >> 16) & 0xffff);
            field.setPrecision((typmod - 4) & 0xffff);
        }
        const QString def = row.at(3);
        const bool serial = def.startsWith(QStringLiteral("nextval("));
        if (!def.isEmpty() && !serial)
            field.setDefaultValue(def);
        field.setAutoValue(serial || !row.at(5).isEmpty());
        fields.push_back(field);
    }
    if (onlyPrimaryKey) {
        for (const QString &key : std::as_const(keyNames)) {
            for (const QSqlField &f : fields) {
                if (f.name() == key)
                    index.append(f);
            }
        }
    } else {
        for (const QSqlField &f : fields)
            index.append(f);
    }
    return index;
}

QSqlRecord QPSQLDriver::record(const QString &tableName) const { return columnsOf(tableName, false); }

QSqlIndex QPSQLDriver::primaryIndex(const QString &tableName) const { return columnsOf(tableName, true); }

QString QPSQLDriver::formatValue(const QSqlField &field, bool trimStrings) const {
    const QVariant value = field.value();
    if (!value.isNull()) {
        if (value.typeId() == QMetaType::Bool)
            return value.toBool() ? QStringLiteral("TRUE") : QStringLiteral("FALSE");
        if (value.typeId() == QMetaType::QByteArray)
            return QStringLiteral("'\\x") + QString::fromLatin1(value.toByteArray().toHex()) + QChar('\'');
    }
    return QSqlDriver::formatValue(field, trimStrings);
}

// A table name may have a schema in front of it, as in "public.contacts": each part is quoted.
QString QPSQLDriver::escapeIdentifier(const QString &identifier, IdentifierType type) const {
    if (identifier.isEmpty() || isIdentifierEscaped(identifier, type))
        return identifier;
    if (type == TableName) {
        const qsizetype dot = identifier.indexOf(QChar('.'));
        if (dot > 0 && dot < identifier.size() - 1)
            return quoted(identifier.left(dot)) + QChar('.') + quoted(identifier.mid(dot + 1));
    }
    return quoted(identifier);
}

bool QPSQLDriver::isIdentifierEscaped(const QString &identifier, IdentifierType type) const {
    static_cast<void>(type);
    return identifier.size() > 2 && identifier.startsWith(QChar('"')) && identifier.endsWith(QChar('"'));
}

QString QPSQLDriver::stripDelimiters(const QString &identifier, IdentifierType type) const {
    if (!isIdentifierEscaped(identifier, type))
        return identifier;
    QString inner = identifier.mid(1, identifier.size() - 2);
    inner.replace(QStringLiteral("\"\""), QStringLiteral("\""));
    return inner;
}

QPSQLResult::QPSQLResult(const QPSQLDriver *driver, std::shared_ptr<QPSQLConnection> connection)
    : QSqlResult(driver), m_connection(std::move(connection)) {
    m_connection->results.push_back(this);
}

QPSQLResult::~QPSQLResult() {
    finalize(true);
    auto &results = m_connection->results;
    results.erase(std::remove(results.begin(), results.end(), this), results.end());
}

void QPSQLResult::finalize(bool deallocate) {
    if (m_result) {
        PQclear(m_result);
        m_result = nullptr;
    }
    if (!m_statement.empty() && deallocate && m_connection->conn) {
        const std::string sql = "DEALLOCATE \"" + m_statement + "\"";
        PQclear(PQexec(m_connection->conn, sql.c_str())); // fails, harmlessly, in a transaction that has failed
    }
    m_statement.clear();
    m_record.clear();
    m_changes = -1;
    m_lastInsertId = QVariant();
    setActive(false);
    setAt(QSql::BeforeFirstRow);
}

void QPSQLResult::fail(PGresult *res, const QString &what) {
    setLastError(makeError(m_connection->conn, res, what, QSqlError::StatementError));
}

// Takes over the result of an execution: reads its status, its fields and the id of an insert.
bool QPSQLResult::take(PGresult *res, const QString &what) {
    if (m_result) {
        PQclear(m_result);
        m_result = nullptr;
    }
    m_record.clear();
    m_lastInsertId = QVariant();
    m_changes = -1;
    if (!res) {
        fail(nullptr, what);
        return false;
    }
    const ExecStatusType status = PQresultStatus(res);
    if (status != PGRES_TUPLES_OK && status != PGRES_COMMAND_OK) {
        fail(res, what);
        PQclear(res);
        return false;
    }
    m_result = res;
    const bool rows = status == PGRES_TUPLES_OK;
    setSelect(rows);
    if (rows) {
        const int columns = PQnfields(res);
        for (int i = 0; i < columns; ++i)
            m_record.append(
                QSqlField(fromUtf8(PQfname(res, i)), typeOfOid(PQftype(res, i), numericalPrecisionPolicy())));
    }
    const char *affected = PQcmdTuples(res);
    if (affected && *affected)
        m_changes = QByteArray(affected).toInt();
    // The id of an insert is the first column of the first row that RETURNING gave back. An insert of a table with
    // OIDs (before PostgreSQL 12) also gives the OID of the row.
    if (std::strncmp(PQcmdStatus(res), "INSERT", 6) == 0) {
        if (rows && PQnfields(res) > 0 && PQntuples(res) > 0)
            m_lastInsertId = valueOf(res, 0, 0, numericalPrecisionPolicy());
        else if (PQoidValue(res) != InvalidOid)
            m_lastInsertId = QVariant(static_cast<uint>(PQoidValue(res)));
    }
    setActive(true);
    if (m_connection->driver)
        m_connection->driver->collectNotifications();
    return true;
}

bool QPSQLResult::reset(const QString &query) {
    finalize(true);
    setQuery(query);
    setLastError(QSqlError());
    if (!m_connection->conn) {
        fail(nullptr, QStringLiteral("Unable to create query"));
        return false;
    }
    // Run as it is, so that several statements may be in the text.
    return take(PQexec(m_connection->conn, query.toUtf8().constData()), QStringLiteral("Unable to create query"));
}

bool QPSQLResult::prepare(const QString &query) {
    static_cast<void>(query);
    finalize(true);
    setSelect(false);
    setLastError(QSqlError());
    PGconn *conn = m_connection->conn;
    if (!conn) {
        fail(nullptr, QStringLiteral("Unable to prepare statement"));
        return false;
    }
    m_sql = numberPlaceholders(executedQuery().toUtf8(), m_parameters);
    m_statement = "nt" + std::to_string(reinterpret_cast<std::uintptr_t>(m_connection.get())) + "_" +
                  std::to_string(m_connection->nextStatement++);
    PGresult *res = PQprepare(conn, m_statement.c_str(), m_sql.constData(), 0, nullptr);
    if (PQresultStatus(res) != PGRES_COMMAND_OK) {
        fail(res, QStringLiteral("Unable to prepare statement"));
        PQclear(res);
        m_statement.clear();
        return false;
    }
    PQclear(res);
    return true;
}

bool QPSQLResult::exec() {
    if (m_statement.empty() || !m_connection->conn) {
        if (!lastError().isValid())
            fail(nullptr, QStringLiteral("Unable to execute statement"));
        return false;
    }
    if (m_result) {
        PQclear(m_result);
        m_result = nullptr;
    }
    setActive(false);
    setAt(QSql::BeforeFirstRow);
    setLastError(QSqlError());

    const QVariantList values = boundValues();
    if (values.size() != m_parameters) {
        setLastError(QSqlError(QStringLiteral("Parameter count mismatch"), QString(), QSqlError::StatementError));
        return false;
    }
    std::vector<QByteArray> texts(static_cast<std::size_t>(m_parameters));
    std::vector<const char *> pointers(static_cast<std::size_t>(m_parameters), nullptr);
    for (int i = 0; i < m_parameters; ++i) {
        const QVariant &value = values.at(i);
        if (value.isNull())
            continue;
        texts[static_cast<std::size_t>(i)] = textOf(value);
        pointers[static_cast<std::size_t>(i)] = texts[static_cast<std::size_t>(i)].constData();
    }
    PGresult *res =
        PQexecPrepared(m_connection->conn, m_statement.c_str(), m_parameters, pointers.data(), nullptr, nullptr, 0);
    return take(res, QStringLiteral("Unable to execute statement"));
}

bool QPSQLResult::fetch(int i) {
    if (i < 0 || !isActive() || !m_result || !isSelect() || i >= PQntuples(m_result))
        return false;
    setAt(i);
    return true;
}

bool QPSQLResult::fetchNext() { return fetch(at() == QSql::BeforeFirstRow ? 0 : at() + 1); }

bool QPSQLResult::fetchFirst() { return fetch(0); }

bool QPSQLResult::fetchLast() { return isActive() && m_result && isSelect() && fetch(PQntuples(m_result) - 1); }

QVariant QPSQLResult::data(int i) {
    if (!m_result || at() < 0 || at() >= PQntuples(m_result) || i < 0 || i >= PQnfields(m_result))
        return QVariant();
    return valueOf(m_result, at(), i, numericalPrecisionPolicy());
}

bool QPSQLResult::isNull(int i) {
    if (!m_result || at() < 0 || at() >= PQntuples(m_result) || i < 0 || i >= PQnfields(m_result))
        return true;
    return PQgetisnull(m_result, at(), i) != 0;
}

int QPSQLResult::size() { return isActive() && m_result && isSelect() ? PQntuples(m_result) : -1; }

int QPSQLResult::numRowsAffected() { return m_changes; }

QSqlRecord QPSQLResult::record() const { return isActive() && isSelect() ? m_record : QSqlRecord(); }

QVariant QPSQLResult::lastInsertId() const { return isActive() ? m_lastInsertId : QVariant(); }

void QPSQLResult::detachFromResultSet() {
    if (m_result && isSelect()) {
        PQclear(m_result);
        m_result = nullptr;
    }
}
