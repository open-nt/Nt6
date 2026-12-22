// MIT License - see LICENSE
#include <QtSerialBus/qcandbcfileparser.h>

#include <QtCore/qfile.h>
#include <QtCore/qnumeric.h>

namespace {

// A token of a DBC statement: a word or number, a quoted string (quoted is set, text without the quotes) or one of
// the punctuation characters : ; | @ ( ) , [ ].
struct Token {
    QString text;
    bool quoted = false;
    bool is(QChar c) const { return !quoted && text.size() == 1 && text[0] == c; }
};

bool isPunctuation(QChar c) {
    switch (c.unicode()) {
    case ':':
    case ';':
    case '|':
    case '@':
    case '(':
    case ')':
    case ',':
    case '[':
    case ']':
        return true;
    default:
        return false;
    }
}

QList<Token> tokenize(QStringView text) {
    QList<Token> tokens;
    qsizetype i = 0;
    const qsizetype n = text.size();
    while (i < n) {
        const QChar c = text[i];
        if (c.isSpace()) {
            ++i;
        } else if (c == QLatin1Char('"')) {
            Token t;
            t.quoted = true;
            ++i;
            while (i < n && text[i] != QLatin1Char('"')) {
                if (text[i] == QLatin1Char('\\') && i + 1 < n)
                    ++i;
                t.text.append(text[i]);
                ++i;
            }
            ++i; // the closing quote
            tokens.append(t);
        } else if (isPunctuation(c)) {
            tokens.append(Token{QString(c), false});
            ++i;
        } else {
            const qsizetype start = i;
            while (i < n && !text[i].isSpace() && !isPunctuation(text[i]) && text[i] != QLatin1Char('"'))
                ++i;
            tokens.append(Token{text.mid(start, i - start).toString(), false});
        }
    }
    return tokens;
}

// Whether the quotes of text are balanced, so that a statement that started on an earlier line has ended.
bool quotesBalanced(QStringView text) {
    bool inside = false;
    for (qsizetype i = 0; i < text.size(); ++i) {
        if (inside && text[i] == QLatin1Char('\\'))
            ++i;
        else if (text[i] == QLatin1Char('"'))
            inside = !inside;
    }
    return !inside;
}

constexpr quint32 ExtendedFlag = 0x80000000u;
constexpr quint32 IndependentSignalsId = 0xC0000000u; // Vector's pseudo-message of signals that belong to none

struct Message {
    QCanMessageDescription description;
    QList<QCanSignalDescription> signalList;
    QHash<QString, qint64> simpleMux; // signal -> the value of mN
};

struct MuxEntry {
    QString switchName;
    QCanSignalDescription::MultiplexValues ranges;
};

} // namespace

class QCanDbcFileParserPrivate {
public:
    QCanDbcFileParser::Error error = QCanDbcFileParser::Error::None;
    QString errorString;
    QStringList warnings;
    QList<QCanMessageDescription> messages;
    QCanDbcFileParser::MessageValueDescriptions valueDescriptions;

    void reset() {
        error = QCanDbcFileParser::Error::None;
        errorString.clear();
        warnings.clear();
        messages.clear();
        valueDescriptions.clear();
    }
    bool parseText(QStringView data, const QString &source);

private:
    // The state of one parse.
    QList<Message> m_parsed;
    QHash<quint32, qsizetype> m_index;
    qsizetype m_current = -1;
    QHash<quint32, QHash<QString, QList<MuxEntry>>> m_extendedMux;
    QHash<quint32, QString> m_messageComments;
    QHash<quint32, QHash<QString, QString>> m_signalComments;
    QHash<quint32, QHash<QString, int>> m_valueTypes;
    QString m_source;
    int m_line = 0;

    void warn(const QString &text) { warnings.append(QStringLiteral("%1:%2: %3").arg(m_source).arg(m_line).arg(text)); }
    static bool toId(const Token &t, quint32 *id);
    void parseStatement(const QList<Token> &tokens);
    void parseMessage(const QList<Token> &tokens);
    void parseSignal(const QList<Token> &tokens);
    void parseComment(const QList<Token> &tokens);
    void parseValues(const QList<Token> &tokens);
    void parseValueType(const QList<Token> &tokens);
    void parseExtendedMux(const QList<Token> &tokens);
    void finish();
};

bool QCanDbcFileParserPrivate::toId(const Token &t, quint32 *id) {
    if (t.quoted)
        return false;
    bool ok = false;
    const qulonglong value = t.text.toULongLong(&ok);
    if (!ok || value > 0xffffffffULL)
        return false;
    *id = static_cast<quint32>(value);
    return true;
}

bool QCanDbcFileParserPrivate::parseText(QStringView data, const QString &source) {
    m_parsed.clear();
    m_index.clear();
    m_current = -1;
    m_extendedMux.clear();
    m_messageComments.clear();
    m_signalComments.clear();
    m_valueTypes.clear();
    m_source = source;

    bool inNamespaces = false;
    QString pending;
    int pendingLine = 0;
    qsizetype pos = 0;
    int lineNumber = 0;
    while (pos <= data.size()) {
        qsizetype end = data.indexOf(QLatin1Char('\n'), pos);
        if (end < 0)
            end = data.size();
        QStringView line = data.mid(pos, end - pos);
        if (line.endsWith(QLatin1Char('\r')))
            line.chop(1);
        pos = end + 1;
        ++lineNumber;

        if (!pending.isEmpty()) {
            pending.append(QLatin1Char('\n'));
            pending.append(line.toString());
            if (!quotesBalanced(pending))
                continue;
            m_line = pendingLine;
            parseStatement(tokenize(pending));
            pending.clear();
            continue;
        }
        if (inNamespaces) {
            // The NS_ section lists keywords, one to an indented line.
            if (line.trimmed().isEmpty() || line.front().isSpace())
                continue;
            inNamespaces = false;
        }
        const QStringView trimmed = line.trimmed();
        if (trimmed.isEmpty() || trimmed.startsWith(QLatin1String("//")))
            continue;
        if (trimmed.startsWith(QLatin1String("NS_")) &&
            (trimmed.size() == 3 || trimmed[3].isSpace() || trimmed[3] == QLatin1Char(':'))) {
            inNamespaces = true;
            continue;
        }
        if (!quotesBalanced(trimmed)) {
            pending = trimmed.toString();
            pendingLine = lineNumber;
            continue;
        }
        m_line = lineNumber;
        parseStatement(tokenize(trimmed));
    }
    if (!pending.isEmpty()) {
        m_line = pendingLine;
        error = QCanDbcFileParser::Error::Parsing;
        errorString = QStringLiteral("%1:%2: a quoted string is not closed").arg(m_source).arg(pendingLine);
        return false;
    }
    finish();
    return true;
}

void QCanDbcFileParserPrivate::parseStatement(const QList<Token> &tokens) {
    if (tokens.isEmpty() || tokens.front().quoted)
        return;
    const QString &keyword = tokens.front().text;
    if (keyword == QLatin1String("BO_"))
        parseMessage(tokens);
    else if (keyword == QLatin1String("SG_"))
        parseSignal(tokens);
    else if (keyword == QLatin1String("CM_"))
        parseComment(tokens);
    else if (keyword == QLatin1String("VAL_"))
        parseValues(tokens);
    else if (keyword == QLatin1String("SIG_VALTYPE_"))
        parseValueType(tokens);
    else if (keyword == QLatin1String("SG_MUL_VAL_"))
        parseExtendedMux(tokens);
    // Everything else (VERSION, BS_, BU_, BA_*, VAL_TABLE_, EV_, ...) is ignored.
}

// BO_ <id> <name> : <size> <transmitter>
void QCanDbcFileParserPrivate::parseMessage(const QList<Token> &tokens) {
    m_current = -1;
    quint32 id = 0;
    if (tokens.size() < 5 || !toId(tokens[1], &id) || tokens[2].quoted || !tokens[3].is(QLatin1Char(':'))) {
        warn(QStringLiteral("a malformed message description is skipped"));
        return;
    }
    if (id == IndependentSignalsId) {
        m_current = -2; // its signals belong to no message and are skipped quietly
        return;
    }
    bool ok = false;
    const uint size = tokens[4].text.toUInt(&ok);
    if (!ok || size > 64) {
        warn(QStringLiteral("message %1 has a malformed size and is skipped").arg(tokens[2].text));
        return;
    }
    const quint32 uniqueId = (id & ExtendedFlag) ? (id & 0x1fffffffu) : id;
    Message message;
    message.description.setUniqueId(static_cast<QtCanBus::UniqueId>(uniqueId));
    message.description.setName(tokens[2].text);
    message.description.setSize(static_cast<quint8>(size));
    if (tokens.size() > 5 && tokens[5].text != QLatin1String("Vector__XXX"))
        message.description.setTransmitter(tokens[5].text);
    if (m_index.contains(uniqueId)) {
        warn(QStringLiteral("message %1 has the identifier of an earlier message and replaces it").arg(tokens[2].text));
        m_current = m_index.value(uniqueId);
        m_parsed[m_current] = message;
        return;
    }
    m_current = m_parsed.size();
    m_index.insert(uniqueId, m_current);
    m_parsed.append(message);
}

// SG_ <name> [M|mN|mNM] : <start>|<length>@<endian><sign> (<factor>,<offset>) [<min>|<max>] "<unit>" <receivers>
void QCanDbcFileParserPrivate::parseSignal(const QList<Token> &tokens) {
    if (m_current < 0) {
        if (m_current == -1)
            warn(QStringLiteral("a signal description outside a message is skipped"));
        return;
    }
    Message &message = m_parsed[m_current];
    qsizetype i = 1;
    auto bad = [&](const QString &what) {
        warn(QStringLiteral("signal %1 of message %2 is skipped: %3")
                 .arg(tokens.size() > 1 ? tokens[1].text : QString(), message.description.name(), what));
    };
    if (tokens.size() < 2 || tokens[1].quoted) {
        bad(QStringLiteral("it has no name"));
        return;
    }
    QCanSignalDescription s;
    s.setName(tokens[i++].text);
    qint64 muxValue = -1;
    if (i < tokens.size() && !tokens[i].quoted && !tokens[i].is(QLatin1Char(':'))) {
        QString mux = tokens[i++].text;
        if (mux == QLatin1String("M")) {
            s.setMultiplexState(QtCanBus::MultiplexState::MultiplexorSwitch);
        } else if (mux.startsWith(QLatin1Char('m'))) {
            const bool alsoSwitch = mux.endsWith(QLatin1Char('M'));
            bool ok = false;
            muxValue = mux.mid(1, mux.size() - (alsoSwitch ? 2 : 1)).toLongLong(&ok);
            if (!ok || muxValue < 0) {
                bad(QStringLiteral("its multiplexer indicator %1 is malformed").arg(mux));
                return;
            }
            s.setMultiplexState(alsoSwitch ? QtCanBus::MultiplexState::SwitchAndSignal
                                           : QtCanBus::MultiplexState::MultiplexedSignal);
        } else {
            bad(QStringLiteral("its multiplexer indicator %1 is malformed").arg(mux));
            return;
        }
    }
    // : start | length @ endian+sign ( factor , offset ) [ min | max ] "unit" receivers
    auto expect = [&](char c) {
        if (i >= tokens.size() || !tokens[i].is(QLatin1Char(c)))
            return false;
        ++i;
        return true;
    };
    auto number = [&](double *out) {
        if (i >= tokens.size() || tokens[i].quoted)
            return false;
        bool ok = false;
        *out = tokens[i++].text.toDouble(&ok);
        return ok;
    };
    double start = 0;
    double length = 0;
    if (!expect(':') || !number(&start) || !expect('|') || !number(&length) || !expect('@') || i >= tokens.size()) {
        bad(QStringLiteral("its layout is malformed"));
        return;
    }
    const QString layout = tokens[i++].text;
    if (layout.size() != 2 || (layout[0] != QLatin1Char('0') && layout[0] != QLatin1Char('1')) ||
        (layout[1] != QLatin1Char('+') && layout[1] != QLatin1Char('-')) || start < 0 || start > 511 || length < 1 ||
        length > 64) {
        bad(QStringLiteral("its layout is malformed"));
        return;
    }
    s.setStartBit(static_cast<quint16>(start));
    s.setBitLength(static_cast<quint16>(length));
    s.setDataEndian(layout[0] == QLatin1Char('1') ? QSysInfo::LittleEndian : QSysInfo::BigEndian);
    s.setDataFormat(layout[1] == QLatin1Char('-') ? QtCanBus::DataFormat::SignedInteger
                                                  : QtCanBus::DataFormat::UnsignedInteger);
    double factor = 0;
    double offset = 0;
    if (!expect('(') || !number(&factor) || !expect(',') || !number(&offset) || !expect(')')) {
        bad(QStringLiteral("its factor and offset are malformed"));
        return;
    }
    s.setFactor(factor);
    s.setOffset(offset);
    double minimum = 0;
    double maximum = 0;
    if (!expect('[') || !number(&minimum) || !expect('|') || !number(&maximum) || !expect(']')) {
        bad(QStringLiteral("its range is malformed"));
        return;
    }
    // [0|0] is how DBC files say that a signal has no range.
    if (!(qFuzzyIsNull(minimum) && qFuzzyIsNull(maximum)))
        s.setRange(minimum, maximum);
    if (i < tokens.size() && tokens[i].quoted)
        s.setPhysicalUnit(tokens[i++].text);
    QStringList receivers;
    for (; i < tokens.size(); ++i)
        if (!tokens[i].quoted && !tokens[i].is(QLatin1Char(',')) && tokens[i].text != QLatin1String("Vector__XXX"))
            receivers.append(tokens[i].text);
    s.setReceiver(receivers.join(QLatin1Char(',')));
    for (const QCanSignalDescription &existing : message.signalList) {
        if (existing.name() == s.name()) {
            bad(QStringLiteral("the message has a signal of that name already"));
            return;
        }
    }
    if (muxValue >= 0)
        message.simpleMux.insert(s.name(), muxValue);
    message.signalList.append(s);
}

// CM_ BO_ <id> "text" ;  CM_ SG_ <id> <signal> "text" ;  (comments on nodes, variables and the file are ignored)
void QCanDbcFileParserPrivate::parseComment(const QList<Token> &tokens) {
    if (tokens.size() < 2)
        return;
    quint32 id = 0;
    if (tokens[1].text == QLatin1String("BO_") && !tokens[1].quoted) {
        if (tokens.size() < 4 || !toId(tokens[2], &id) || !tokens[3].quoted) {
            warn(QStringLiteral("a malformed message comment is skipped"));
            return;
        }
        m_messageComments.insert((id & ExtendedFlag) ? (id & 0x1fffffffu) : id, tokens[3].text);
    } else if (tokens[1].text == QLatin1String("SG_") && !tokens[1].quoted) {
        if (tokens.size() < 5 || !toId(tokens[2], &id) || tokens[3].quoted || !tokens[4].quoted) {
            warn(QStringLiteral("a malformed signal comment is skipped"));
            return;
        }
        m_signalComments[(id & ExtendedFlag) ? (id & 0x1fffffffu) : id].insert(tokens[3].text, tokens[4].text);
    }
}

// VAL_ <id> <signal> <value> "text" ... ;  (VAL_ of environment variables, without an id, is ignored)
void QCanDbcFileParserPrivate::parseValues(const QList<Token> &tokens) {
    quint32 id = 0;
    if (tokens.size() < 3 || !toId(tokens[1], &id))
        return;
    if (id == IndependentSignalsId)
        return;
    const quint32 uniqueId = (id & ExtendedFlag) ? (id & 0x1fffffffu) : id;
    const QString signalName = tokens[2].text;
    QCanDbcFileParser::ValueDescriptions values;
    qsizetype i = 3;
    while (i + 1 < tokens.size() && !tokens[i].is(QLatin1Char(';'))) {
        bool ok = false;
        const qint64 raw = tokens[i].text.toLongLong(&ok);
        if (!ok || tokens[i].quoted || !tokens[i + 1].quoted) {
            warn(QStringLiteral("the value descriptions of signal %1 are malformed and skipped").arg(signalName));
            return;
        }
        values.insert(static_cast<quint32>(raw), tokens[i + 1].text);
        i += 2;
    }
    valueDescriptions[static_cast<QtCanBus::UniqueId>(uniqueId)].insert(signalName, values);
}

// SIG_VALTYPE_ <id> <signal> : <1 float | 2 double> ;
void QCanDbcFileParserPrivate::parseValueType(const QList<Token> &tokens) {
    quint32 id = 0;
    qsizetype typeAt = 3;
    if (tokens.size() > 3 && tokens[3].is(QLatin1Char(':')))
        typeAt = 4;
    if (tokens.size() <= typeAt || !toId(tokens[1], &id)) {
        warn(QStringLiteral("a malformed signal value type is skipped"));
        return;
    }
    bool ok = false;
    const int type = tokens[typeAt].text.toInt(&ok);
    if (!ok) {
        warn(QStringLiteral("a malformed signal value type is skipped"));
        return;
    }
    m_valueTypes[(id & ExtendedFlag) ? (id & 0x1fffffffu) : id].insert(tokens[2].text, type);
}

// SG_MUL_VAL_ <id> <signal> <switch> <from>-<to>, <from>-<to> ... ;
void QCanDbcFileParserPrivate::parseExtendedMux(const QList<Token> &tokens) {
    quint32 id = 0;
    if (tokens.size() < 5 || !toId(tokens[1], &id) || tokens[2].quoted || tokens[3].quoted) {
        warn(QStringLiteral("a malformed extended multiplexing description is skipped"));
        return;
    }
    MuxEntry entry;
    entry.switchName = tokens[3].text;
    for (qsizetype i = 4; i < tokens.size(); ++i) {
        if (tokens[i].is(QLatin1Char(',')) || tokens[i].is(QLatin1Char(';')))
            continue;
        const QStringList bounds = tokens[i].text.split(QLatin1Char('-'));
        bool okLow = false;
        bool okHigh = false;
        const qint64 low = bounds.size() == 2 ? bounds[0].toLongLong(&okLow) : 0;
        const qint64 high = bounds.size() == 2 ? bounds[1].toLongLong(&okHigh) : 0;
        if (!okLow || !okHigh) {
            warn(QStringLiteral("a malformed extended multiplexing description is skipped"));
            return;
        }
        entry.ranges.append(QCanSignalDescription::MultiplexValueRange{QVariant(static_cast<qlonglong>(low)),
                                                                       QVariant(static_cast<qlonglong>(high))});
    }
    m_extendedMux[(id & ExtendedFlag) ? (id & 0x1fffffffu) : id][tokens[2].text].append(entry);
}

void QCanDbcFileParserPrivate::finish() {
    m_line = 0;
    for (Message &message : m_parsed) {
        const auto id = static_cast<quint32>(message.description.uniqueId());
        message.description.setComment(m_messageComments.value(id));
        const QHash<QString, QString> comments = m_signalComments.value(id);
        const QHash<QString, int> types = m_valueTypes.value(id);
        const QHash<QString, QList<MuxEntry>> extended = m_extendedMux.value(id);
        QStringList switches;
        for (const QCanSignalDescription &s : message.signalList)
            if (s.multiplexState() == QtCanBus::MultiplexState::MultiplexorSwitch)
                switches.append(s.name());
        QList<QCanSignalDescription> kept;
        for (QCanSignalDescription s : message.signalList) {
            s.setComment(comments.value(s.name()));
            const int type = types.value(s.name(), 0);
            if (type == 1 || type == 2) {
                if (s.bitLength() != (type == 1 ? 32 : 64)) {
                    warn(QStringLiteral("signal %1 of message %2 is skipped: a %3 needs %4 bits")
                             .arg(s.name(), message.description.name(),
                                  type == 1 ? QStringLiteral("float") : QStringLiteral("double"),
                                  QString::number(type == 1 ? 32 : 64)));
                    continue;
                }
                s.setDataFormat(type == 1 ? QtCanBus::DataFormat::Float : QtCanBus::DataFormat::Double);
            }
            if (extended.contains(s.name())) {
                QCanSignalDescription::MultiplexSignalValues values;
                for (const MuxEntry &entry : extended.value(s.name()))
                    values[entry.switchName].append(entry.ranges);
                s.setMultiplexSignals(values);
                if (s.multiplexState() == QtCanBus::MultiplexState::None)
                    s.setMultiplexState(QtCanBus::MultiplexState::MultiplexedSignal);
                else if (s.multiplexState() == QtCanBus::MultiplexState::MultiplexorSwitch)
                    s.setMultiplexState(QtCanBus::MultiplexState::SwitchAndSignal);
            } else if (message.simpleMux.contains(s.name())) {
                if (switches.size() != 1) {
                    warn(QStringLiteral("signal %1 of message %2 is skipped: the message has %3 multiplexor switches")
                             .arg(s.name(), message.description.name())
                             .arg(switches.size()));
                    continue;
                }
                s.addMultiplexSignal(switches.front(),
                                     QVariant(static_cast<qlonglong>(message.simpleMux.value(s.name()))));
            }
            kept.append(s);
        }
        message.description.setSignalDescriptions(kept);
        if (kept.isEmpty())
            warn(QStringLiteral("message %1 has no signals").arg(message.description.name()));
        messages.append(message.description);
    }
    m_parsed.clear();
    m_index.clear();
}

/*!
    \class QCanDbcFileParser
    \inmodule NtSerialBus
    \brief The QCanDbcFileParser class reads the message descriptions of DBC files.
    \since 6.5

    DBC files describe the messages of a CAN network and the signals that they carry. The parser
    turns them into QCanMessageDescription objects for QCanFrameProcessor:

    \code
    QCanDbcFileParser parser;
    if (!parser.parse(QStringLiteral("vehicle.dbc")))
        qWarning() << parser.errorString();
    for (const QString &warning : parser.warnings())
        qWarning() << warning;

    QCanFrameProcessor processor;
    processor.setUniqueIdDescription(QCanDbcFileParser::uniqueIdDescription());
    processor.setMessageDescriptions(parser.messageDescriptions());
    \endcode

    These statements are read: \c BO_ (messages), \c SG_ (signals, with simple and \c mNM
    multiplexing), \c SIG_VALTYPE_ (float and double signals), \c SG_MUL_VAL_ (extended
    multiplexing), \c CM_ (the comments of messages and signals) and \c VAL_ (the texts of raw
    values, see messageValueDescriptions()). Others, such as attributes, are skipped. A malformed
    message or signal is skipped with a warning; an unclosed quoted string fails the parse.

    The unique identifier of a message is its frame identifier without the flag (bit 31) that
    marks extended identifiers in DBC files.

    \differences
    Files are read as UTF-8. The \c VECTOR__INDEPENDENT_SIG_MSG pseudo-message is skipped. Whether
    a message with an identifier below 0x800 uses the extended format is not kept: QCanBusFrame
    chooses the format from the identifier.
    \enddifferences

    \sa QCanFrameProcessor
*/

/*!
    \enum QCanDbcFileParser::Error

    This enum describes the errors of the parser.

    \value None No error.
    \value FileReading A file could not be read.
    \value Parsing A file could not be parsed.
*/

/*!
    \typedef QCanDbcFileParser::ValueDescriptions

    A hash of raw signal values to their texts.
*/

/*!
    \typedef QCanDbcFileParser::SignalValueDescriptions

    A hash of signal names to their ValueDescriptions.
*/

/*!
    \typedef QCanDbcFileParser::MessageValueDescriptions

    A hash of the unique identifiers of messages to their SignalValueDescriptions.
*/

/*!
    Constructs a parser.
*/
QCanDbcFileParser::QCanDbcFileParser() : d(std::make_unique<QCanDbcFileParserPrivate>()) {}

/*!
    Destroys the parser.
*/
QCanDbcFileParser::~QCanDbcFileParser() = default;

/*!
    Parses the file \a fileName, replacing the results of earlier parses. Returns \c true on
    success; otherwise returns \c false and sets error().
*/
bool QCanDbcFileParser::parse(const QString &fileName) { return parse(QStringList{fileName}); }

/*!
    \overload

    Parses the files \a fileNames, one after the other, and collects the messages of all of them.
    Stops at the first file that fails.
*/
bool QCanDbcFileParser::parse(const QStringList &fileNames) {
    d->reset();
    for (const QString &fileName : fileNames) {
        QFile file(fileName);
        if (!file.open(QIODevice::ReadOnly)) {
            d->error = Error::FileReading;
            d->errorString = QStringLiteral("cannot read %1: %2").arg(fileName, file.errorString());
            return false;
        }
        const QString text = QString::fromUtf8(file.readAll());
        if (!d->parseText(text, fileName))
            return false;
    }
    return true;
}

/*!
    Parses the text \a data of a DBC file, replacing the results of earlier parses. Returns
    \c true on success; otherwise returns \c false and sets error().

    \since 6.7
*/
bool QCanDbcFileParser::parseData(QStringView data) {
    d->reset();
    return d->parseText(data, QStringLiteral("data"));
}

/*!
    Returns the message descriptions of the files parsed, in the order of the files.
*/
QList<QCanMessageDescription> QCanDbcFileParser::messageDescriptions() const { return d->messages; }

/*!
    Returns the texts that \c VAL_ statements give to raw signal values, by the unique identifier of
    the message and the name of the signal:

    \code
    const auto texts = parser.messageValueDescriptions();
    QString gear = texts.value(QtCanBus::UniqueId{0x200}).value(QStringLiteral("Gear")).value(3);
    \endcode
*/
QCanDbcFileParser::MessageValueDescriptions QCanDbcFileParser::messageValueDescriptions() const {
    return d->valueDescriptions;
}

/*!
    Returns the error of the last parse.

    \sa errorString()
*/
QCanDbcFileParser::Error QCanDbcFileParser::error() const { return d->error; }

/*!
    Returns a description of the error of the last parse, or an empty string.

    \sa error()
*/
QString QCanDbcFileParser::errorString() const { return d->errorString; }

/*!
    Returns the problems of the last parse that did not stop it, such as a malformed signal that was
    skipped. Each starts with the file and line.
*/
QStringList QCanDbcFileParser::warnings() const { return d->warnings; }

/*!
    Returns the description of the unique identifier of the messages of DBC files: the 29 low bits
    of the frame identifier. Give it to QCanFrameProcessor::setUniqueIdDescription().
*/
QCanUniqueIdDescription QCanDbcFileParser::uniqueIdDescription() {
    QCanUniqueIdDescription description;
    description.setSource(QtCanBus::DataSource::FrameId);
    description.setStartBit(0);
    description.setBitLength(29);
    description.setEndian(QSysInfo::LittleEndian);
    return description;
}
