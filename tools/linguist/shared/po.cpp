// MIT License - see LICENSE
//
// GNU gettext PO and POT files, as lconvert writes and reads them: a message's context and disambiguation in msgctxt
// ("Context|disambiguation", with "~" and "|" escaped by a "~"), "#, fuzzy" for an unfinished translation, "#~" for
// an obsolete message, "#|" for the previous source text, and the header's fields in extras named po-header-<field>.

#include "translator.h"

#include <QtCore/qhash.h>
#include <QtCore/qregularexpression.h>

#include <algorithm>
#include <utility>
#include <string_view>

namespace NtLinguist {

namespace {

// The longest line lconvert writes, in characters, prefix and quotes included.
constexpr qsizetype kWidth = 79;

// lconvert joins the length variants of a translation with this character in a PO file.
constexpr char16_t kPoVariantSeparator = 0x2762;

// The Plural-Forms expression lconvert writes for each set of numerus rules (as numerusRules() gives them).
struct PluralForms {
    std::string_view rules;
    const char *forms;
};

const PluralForms kPluralForms[] = {
    {std::string_view("\x01\x01", 2), "nplurals=2; plural=(n != 1);"},
    {std::string_view("\x03\x01", 2), "nplurals=2; plural=(n > 1);"},
    {std::string_view("\x11\x01\xfd\x29\x0b", 5), "nplurals=2; plural=(n%10==1 && n%100!=11 ? 0 : 1);"},
    {std::string_view("\x01\x01\xff\x01\x02", 5), "nplurals=3; plural=(n==1 ? 0 : n==2 ? 1 : 2);"},
    {std::string_view("\x01\x01\xff\x04\x02\x04", 6), "nplurals=3; plural=((n==1) ? 0 : (n>=2 && n<=4) ? 1 : 2);"},
    {std::string_view("\x11\x01\xff\x11\x02", 5), "nplurals=3; plural=(n%100==1 ? 0 : n%100==2 ? 1 : 2);"},
    {std::string_view("\x01\x01\xff\x01\x00\xfe\x24\x01\x13", 9),
     "nplurals=3; plural=(n==1 ? 0 : (n==0 || (n%100 > 0 && n%100 < 20)) ? 1 : 2);"},
    {std::string_view("\x01\x01\xff\x14\x02\x04\xfd\x2c\x0a\x13", 10),
     "nplurals=3; plural=(n==1 ? 0 : n%10>=2 && n%10<=4 && (n%100<10 || n%100>=20) ? 1 : 2);"},
    {std::string_view("\x11\x01\xfd\x29\x0b\xff\x09\x00", 8),
     "nplurals=3; plural=(n%10==1 && n%100!=11 ? 0 : n != 0 ? 1 : 2);"},
    {std::string_view("\x11\x01\xfd\x29\x0b\xff\x14\x02\x04\xfd\x2c\x0a\x13", 13),
     "nplurals=3; plural=(n%10==1 && n%100!=11 ? 0 : n%10>=2 && n%10<=4 && (n%100<10 || n%100>=20) ? 1 : 2);"},
    {std::string_view("\x11\x01\xfd\x29\x0b\xff\x19\x00\xfd\x2c\x0a\x13", 12),
     "nplurals=3; plural=(n%10==1 && n%100!=11 ? 0 : n%10>=2 && (n%100<10 || n%100>=20) ? 1 : 2);"},
    {std::string_view("\x01\x01\xfe\x01\x0b\xff\x01\x02\xfe\x01\x0c\xff\x04\x03\x13", 15),
     "nplurals=4; plural=(n==1 || n==11) ? 0 : (n==2 || n==12) ? 1 : (n > 2 && n < 20) ? 2 : 3;"},
    {std::string_view("\x01\x01\xff\x01\x00\xfe\x24\x01\x0a\xff\x24\x0b\x13", 13),
     "nplurals=4; plural=(n==1 ? 0 : (n==0 || (n%100>=1 && n%100<=10)) ? 1 : (n%100>=11 && n%100<=19) ? 2 : 3);"},
    {std::string_view("\x21\x01\xff\x21\x02\xff\x24\x03\x04", 9),
     "nplurals=4; plural=(n%100==1 ? 0 : n%100==2 ? 1 : n%100==3 || n%100==4 ? 2 : 3);"},
    {std::string_view("\x01\x00\xff\x01\x01\xff\x04\x02\x05\xff\x01\x06", 12),
     "nplurals=5; plural=(n==0 ? 0 : n==1 ? 1 : (n>=2 && n<=5) ? 2 : n==6 ? 3 : 4);"},
    {std::string_view("\x01\x00\xff\x01\x01\xff\x01\x02\xff\x24\x03\x0a\xff\x2a\x0b", 15),
     "nplurals=6; plural=(n==0 ? 0 : n==1 ? 1 : n==2 ? 2 : (n%100>=3 && n%100<=10) ? 3 : n%100>=11 ? 4 : 5);"},
};

// The Plural-Forms value of `language`: empty if lconvert does not know the language.
QString pluralForms(const QString &language) {
    const QByteArray rules = numerusRules(language);
    if (rules.isEmpty()) {
        QString name = language;
        name.replace(QLatin1Char('-'), QLatin1Char('_'));
        // A variant ("sr@latin") is not a locale lconvert knows.
        return localeName(name).isEmpty() || name.contains(QLatin1Char('@')) ? QString()
                                                                             : QStringLiteral("nplurals=1; plural=0;");
    }
    const std::string_view r(rules.constData(), static_cast<std::size_t>(rules.size()));
    for (const PluralForms &p : kPluralForms) {
        if (p.rules == r)
            return QString::fromLatin1(p.forms);
    }
    return QString();
}

QString extra(const QList<std::pair<QString, QString>> &extras, const QString &name) {
    for (const auto &e : extras) {
        if (e.first == name)
            return e.second;
    }
    return QString();
}

QString escape(const QString &text) {
    QString out;
    out.reserve(text.size());
    for (qsizetype i = 0; i < text.size(); ++i) {
        const QChar c = text.at(i);
        switch (c.unicode()) {
        case '"':
            out += QLatin1String("\\\"");
            break;
        case '\\':
            out += QLatin1String("\\\\");
            break;
        case '\a':
            out += QLatin1String("\\a");
            break;
        case '\b':
            out += QLatin1String("\\b");
            break;
        case '\t':
            out += QLatin1String("\\t");
            break;
        case '\n':
            out += QLatin1String("\\n");
            break;
        case '\v':
            out += QLatin1String("\\v");
            break;
        case '\f':
            out += QLatin1String("\\f");
            break;
        case '\r':
            out += QLatin1String("\\r");
            break;
        default:
            if (c.unicode() < 0x20) {
                out += QStringLiteral("\\x%1").arg(c.unicode(), 0, 16);
                // A hexadecimal digit after it would be read as part of the escape: the string is cut there.
                if (i + 1 < text.size() && QStringLiteral("0123456789abcdefABCDEF").contains(text.at(i + 1)))
                    out += QLatin1String("\"\"");
            } else {
                out += c;
            }
        }
    }
    return out;
}

// Writes `keyword "text"`, every line starting with `prefix`: on one line if it fits and has no line break but at its
// end, otherwise as `keyword ""` followed by lines broken after each line break and, to fit, after a space.
void writeString(QString *out, const QString &prefix, const QString &keyword, const QString &text, bool wrap = true) {
    const QString escaped = escape(text);
    const qsizetype inner = escaped.indexOf(QLatin1String("\\n"));
    const QString single = prefix + keyword + QLatin1String(" \"") + escaped + QLatin1Char('"');
    if ((inner < 0 || inner == escaped.size() - 2) && single.size() <= kWidth) {
        *out += single + QLatin1Char('\n');
        return;
    }
    *out += prefix + keyword + QLatin1String(" \"\"\n");
    // The pieces: up to and including a space or a line break.
    QStringList pieces;
    qsizetype start = 0;
    for (qsizetype i = 0; i < escaped.size(); ++i) {
        const bool lineBreak =
            escaped.at(i) == QLatin1Char('\\') && i + 1 < escaped.size() && escaped.at(i + 1) == QLatin1Char('n');
        if (escaped.at(i) == QLatin1Char('\\')) {
            ++i; // an escape is never split
            if (lineBreak) {
                pieces.append(escaped.mid(start, i + 1 - start) + QChar(0)); // a line ends here
                start = i + 1;
            }
            continue;
        }
        if (wrap && escaped.at(i) == QLatin1Char(' ')) {
            pieces.append(escaped.mid(start, i + 1 - start));
            start = i + 1;
        }
    }
    if (start < escaped.size())
        pieces.append(escaped.mid(start));
    QString line;
    const auto flush = [&] {
        *out += prefix + QLatin1Char('"') + line + QLatin1String("\"\n");
        line.clear();
    };
    for (QString piece : pieces) {
        const bool ends = piece.endsWith(QChar(0));
        if (ends)
            piece.chop(1);
        if (!line.isEmpty() && prefix.size() + 2 + line.size() + piece.size() > kWidth)
            flush();
        line += piece;
        if (ends)
            flush();
    }
    if (!line.isEmpty())
        flush();
}

// The msgctxt of a message: its context and disambiguation, or its disambiguation alone in a file without contexts.
QString msgctxt(const Message &m, bool contexts) {
    if (!contexts)
        return m.comment;
    const auto esc = [](QString s) {
        s.replace(QLatin1Char('~'), QLatin1String("~~"));
        s.replace(QLatin1Char('|'), QLatin1String("~|"));
        return s;
    };
    if (m.context.isEmpty())
        return esc(m.comment);
    return esc(m.context) + QLatin1Char('|') + esc(m.comment);
}

void writeComments(QString *out, const QString &prefix, const QString &text) {
    if (text.isEmpty())
        return;
    for (const QString &line : text.split(QLatin1Char('\n')))
        *out += (line.isEmpty() ? prefix.trimmed() : prefix + line) + QLatin1Char('\n');
}

} // namespace

QByteArray writePo(const Translator &t, bool pot) {
    const bool contexts =
        std::any_of(t.messages.cbegin(), t.messages.cend(), [](const Message &m) { return !m.context.isEmpty(); });
    QString out;
    const QString headerComment = extra(t.extras, QStringLiteral("po-header_comment"));
    if (!headerComment.isEmpty())
        out += headerComment + QLatin1Char('\n');

    // The header: the fields of the file read (po-headers), then the ones lconvert always writes.
    const QString forms = pluralForms(t.language);
    const auto generated = [&](const QString &field, QString *value) {
        if (field == QLatin1String("MIME-Version"))
            *value = QStringLiteral("1.0");
        else if (field == QLatin1String("Content-Type"))
            *value = QStringLiteral("text/plain; charset=UTF-8");
        else if (field == QLatin1String("Content-Transfer-Encoding"))
            *value = QStringLiteral("8bit");
        else if (field == QLatin1String("Plural-Forms"))
            *value = forms;
        else if (field == QLatin1String("X-Language"))
            *value = t.language;
        else if (field == QLatin1String("X-Source-Language"))
            *value = t.sourceLanguage;
        else if (field == QLatin1String("X-Qt-Contexts"))
            *value = contexts ? QStringLiteral("true") : QString();
        else
            return false;
        return true;
    };
    QString header;
    QStringList written;
    const QString listed = extra(t.extras, QStringLiteral("po-headers"));
    for (const QString &field : listed.split(QLatin1Char(','), Qt::SkipEmptyParts)) {
        QString value;
        const bool own = generated(field, &value);
        if (!own) {
            QString key = field.toLower();
            key.replace(QLatin1Char('-'), QLatin1Char('_'));
            value = extra(t.extras, QLatin1String("po-header-") + key);
        }
        written.append(field);
        if (!own || !value.isEmpty()) // a field of the file is kept even when empty
            header += field + QLatin1String(": ") + value + QLatin1Char('\n');
    }
    for (const char *f : {"MIME-Version", "Content-Type", "Content-Transfer-Encoding", "Plural-Forms", "X-Language",
                          "X-Source-Language", "X-Qt-Contexts"}) {
        const QString field = QString::fromLatin1(f);
        QString value;
        if (!written.contains(field) && generated(field, &value) && !value.isEmpty())
            header += field + QLatin1String(": ") + value + QLatin1Char('\n');
    }
    writeString(&out, QString(), QStringLiteral("msgid"), QString());
    writeString(&out, QString(), QStringLiteral("msgstr"), header, false); // a field is never broken

    for (const Message &m : t.messages) {
        out += QLatin1Char('\n');
        writeComments(&out, QStringLiteral("# "), m.translatorComment);
        writeComments(&out, QStringLiteral("#. "), m.extraComment);
        if (!m.id.isEmpty())
            out += QLatin1String("#. ts-id ") + m.id + QLatin1Char('\n');
        // The references: the locations, then those of the file read that had no line.
        QStringList refs;
        for (const Location &l : m.locations)
            refs.append(l.fileName + QLatin1Char(':') + QString::number(l.line));
        refs += extra(m.extras, QStringLiteral("po-references")).split(QLatin1Char(' '), Qt::SkipEmptyParts);
        if (!refs.isEmpty()) {
            QString line = QStringLiteral("#:");
            for (const QString &r : std::as_const(refs)) {
                const QString ref = QLatin1Char(' ') + r;
                if (line.size() > 2 && line.size() + ref.size() > kWidth) {
                    out += line + QLatin1Char('\n');
                    line = QStringLiteral("#:");
                }
                line += ref;
            }
            out += line + QLatin1Char('\n');
        }
        const bool old = m.type == Message::Type::Obsolete || m.type == Message::Type::Vanished;
        QStringList flags;
        if (!pot && (m.type == Message::Type::Unfinished || m.type == Message::Type::Obsolete) &&
            !m.isTranslationEmpty())
            flags.append(QStringLiteral("fuzzy"));
        // A text with Qt's placeholders (%1, %n; not %L1) is marked as such, unless the file gave it a format.
        const QString poFlags = extra(m.extras, QStringLiteral("po-flags"));
        if (!poFlags.contains(QLatin1String("-format")) &&
            m.sourceText.contains(QRegularExpression(QStringLiteral("%[0-9n]"))))
            flags.append(QStringLiteral("qt-format"));
        if (!poFlags.isEmpty())
            flags.append(poFlags);
        if (!flags.isEmpty())
            out += QLatin1String("#, ") + flags.join(QLatin1String(", ")) + QLatin1Char('\n');
        const QString previous = QStringLiteral("#| ");
        if (!m.oldComment.isEmpty())
            writeString(&out, previous, QStringLiteral("msgctxt"), m.oldComment);
        if (!m.oldSourceText.isEmpty())
            writeString(&out, previous, QStringLiteral("msgid"), m.oldSourceText);
        const QString oldPlural = extra(m.extras, QStringLiteral("po-old_msgid_plural"));
        if (!oldPlural.isEmpty())
            writeString(&out, previous, QStringLiteral("msgid_plural"), oldPlural);

        const QString prefix = old ? QStringLiteral("#~ ") : QString();
        const QString context = msgctxt(m, contexts);
        if (!context.isEmpty())
            writeString(&out, prefix, QStringLiteral("msgctxt"), context);
        writeString(&out, prefix, QStringLiteral("msgid"), m.sourceText);
        const auto translation = [&](qsizetype i) {
            if (pot || i >= m.translations.size())
                return QString();
            QString s = m.translations.at(i);
            s.replace(QChar(kVariantSeparator), QChar(kPoVariantSeparator));
            return s;
        };
        if (m.plural) {
            const QString plural = extra(m.extras, QStringLiteral("po-msgid_plural"));
            writeString(&out, prefix, QStringLiteral("msgid_plural"), plural.isEmpty() ? m.sourceText : plural);
            // A template has one empty form.
            for (qsizetype i = 0; i < (pot ? 1 : std::max<qsizetype>(m.translations.size(), 1)); ++i)
                writeString(&out, prefix, QStringLiteral("msgstr[%1]").arg(i), translation(i));
        } else {
            writeString(&out, prefix, QStringLiteral("msgstr"), translation(0));
        }
    }
    return out.toUtf8();
}

namespace {

// One entry of a PO file, as read.
struct PoEntry {
    QStringList translatorComments;
    QString extraComment;
    QString id;
    QStringList references;
    QStringList flags;
    QString oldContext, oldSource, oldPlural;
    bool hasOldContext = false, hasOldSource = false, hasOldPlural = false;
    bool obsolete = false;
    bool hasContext = false, hasPlural = false, hasTranslation = false;
    QString context, source, plural;
    QStringList translations;
    bool started() const { return hasContext || !source.isNull() || hasTranslation; }
};

class PoReader {
public:
    PoReader(const QByteArray &data) : m_lines(QString::fromUtf8(data).split(QLatin1Char('\n'))) {}

    bool read(Translator *t, const QString &fileName, QString *error);

private:
    // Reads the quoted strings of line `n` from `pos` on, joined, into *into. Returns false after an error.
    bool strings(const QString &line, qsizetype pos, QString *into);
    void finish();
    void fail(const QString &message) { m_errors.append(message); }

    QStringList m_lines;
    qsizetype m_line = 0; // counted from 1, for the messages
    QStringList m_errors;
    QList<PoEntry> m_entries;
    PoEntry m_entry;
    QString *m_last = nullptr; // what a line with only a string continues
};

bool PoReader::strings(const QString &line, qsizetype pos, QString *into) {
    QString text;
    bool any = false;
    while (true) {
        while (pos < line.size() && line.at(pos).isSpace())
            ++pos;
        if (pos >= line.size())
            break;
        if (line.at(pos) != QLatin1Char('"')) {
            if (!any)
                fail(QStringLiteral("PO-format error in line %1: '%2'").arg(m_line).arg(line));
            else
                fail(QStringLiteral("PO parsing error: extra characters on line %1.").arg(m_line));
            return false;
        }
        any = true;
        ++pos;
        bool closed = false;
        while (pos < line.size()) {
            const QChar c = line.at(pos++);
            if (c == QLatin1Char('"')) {
                closed = true;
                break;
            }
            if (c != QLatin1Char('\\')) {
                text += c;
                continue;
            }
            if (pos >= line.size())
                break;
            const QChar e = line.at(pos++);
            switch (e.unicode()) {
            case 'n':
                text += QLatin1Char('\n');
                break;
            case 't':
                text += QLatin1Char('\t');
                break;
            case 'r':
                text += QLatin1Char('\r');
                break;
            case 'a':
                text += QLatin1Char('\a');
                break;
            case 'b':
                text += QLatin1Char('\b');
                break;
            case 'f':
                text += QLatin1Char('\f');
                break;
            case 'v':
                text += QLatin1Char('\v');
                break;
            case '\\':
                text += QLatin1Char('\\');
                break;
            case '"':
                text += QLatin1Char('"');
                break;
            case 'x': {
                uint value = 0;
                while (pos < line.size() && QStringLiteral("0123456789abcdefABCDEF").contains(line.at(pos)))
                    value = value * 16 +
                            static_cast<uint>(QStringLiteral("0123456789abcdef").indexOf(line.at(pos++).toLower()));
                text += QChar(static_cast<char16_t>(value));
                break;
            }
            default:
                if (e >= QLatin1Char('0') && e <= QLatin1Char('7')) {
                    uint value = static_cast<uint>(e.unicode() - '0');
                    for (int k = 0; k < 2 && pos < line.size() && line.at(pos) >= QLatin1Char('0') &&
                                    line.at(pos) <= QLatin1Char('7');
                         ++k)
                        value = value * 8 + static_cast<uint>(line.at(pos++).unicode() - '0');
                    text += QChar(static_cast<char16_t>(value));
                } else {
                    fail(QStringLiteral("PO parsing error: invalid escape '\\%1' (line %2).").arg(e).arg(m_line));
                }
            }
        }
        if (!closed) {
            fail(QStringLiteral("PO parsing error: premature end of line %1.").arg(m_line));
            return false;
        }
    }
    *into += text;
    return true;
}

void PoReader::finish() {
    if (m_entry.started())
        m_entries.append(m_entry);
    m_entry = PoEntry();
    m_last = nullptr;
}

bool PoReader::read(Translator *t, const QString &fileName, QString *error) {
    const auto keyword = [](const QString &rest, const QString &word) {
        return rest.startsWith(word) && (rest.size() == word.size() || rest.at(word.size()).isSpace() ||
                                         rest.at(word.size()) == QLatin1Char('"'));
    };
    for (QString line : std::as_const(m_lines)) {
        ++m_line;
        if (line.endsWith(QLatin1Char('\r')))
            line.chop(1);
        if (line.trimmed().isEmpty())
            continue;
        // A comment, a context or a source text after a translation begins the next entry.
        const bool commentLine = line.startsWith(QLatin1Char('#')) && !line.startsWith(QLatin1String("#~"));
        QString rest = line;
        bool obsolete = false;
        if (line.startsWith(QLatin1String("#~"))) {
            rest = line.mid(2);
            if (rest.startsWith(QLatin1Char('|')))
                continue; // the previous text of an obsolete message is not kept
            rest = rest.trimmed();
            obsolete = true;
        }
        if (commentLine) {
            if (m_entry.hasTranslation)
                finish();
            m_last = nullptr;
            if (line.startsWith(QLatin1String("#,"))) {
                for (const QString &flag : line.mid(2).split(QLatin1Char(','), Qt::SkipEmptyParts))
                    m_entry.flags.append(flag.trimmed());
            } else if (line.startsWith(QLatin1String("#."))) {
                const QString text = line.mid(2).trimmed();
                if (text.startsWith(QLatin1String("ts-id ")))
                    m_entry.id = text.mid(6);
                else
                    m_entry.extraComment += text;
            } else if (line.startsWith(QLatin1String("#:"))) {
                m_entry.references += line.mid(2).split(QLatin1Char(' '), Qt::SkipEmptyParts);
            } else if (line.startsWith(QLatin1String("#|"))) {
                const QString old = line.mid(2).trimmed();
                QString *into = nullptr;
                qsizetype at = 0;
                if (keyword(old, QStringLiteral("msgctxt"))) {
                    into = &m_entry.oldContext, m_entry.hasOldContext = true, at = 7;
                } else if (keyword(old, QStringLiteral("msgid_plural"))) {
                    into = &m_entry.oldPlural, m_entry.hasOldPlural = true, at = 12;
                } else if (keyword(old, QStringLiteral("msgid"))) {
                    into = &m_entry.oldSource, m_entry.hasOldSource = true, at = 5;
                } else if (old.startsWith(QLatin1Char('"'))) {
                    into = m_last;
                }
                if (into && strings(old, at, into))
                    m_last = into;
            } else if (line.size() == 1 || line.at(1) == QLatin1Char(' ')) {
                m_entry.translatorComments.append(line.mid(2));
            }
            continue;
        }
        QString *into = nullptr;
        qsizetype at = 0;
        if (keyword(rest, QStringLiteral("msgctxt"))) {
            if (m_entry.hasTranslation || m_entry.hasContext || !m_entry.source.isNull())
                finish();
            m_entry.hasContext = true;
            m_entry.context = QStringLiteral("");
            into = &m_entry.context, at = 7;
        } else if (keyword(rest, QStringLiteral("msgid_plural"))) {
            m_entry.hasPlural = true;
            m_entry.plural = QStringLiteral("");
            into = &m_entry.plural, at = 12;
        } else if (keyword(rest, QStringLiteral("msgid"))) {
            if (m_entry.hasTranslation || !m_entry.source.isNull())
                finish();
            m_entry.source = QStringLiteral("");
            into = &m_entry.source, at = 5;
        } else if (rest.startsWith(QLatin1String("msgstr"))) {
            // msgstr or msgstr[n]: the forms come in order, whatever the brackets hold.
            qsizetype after = rest.indexOf(QLatin1Char('"'));
            if (after < 0)
                after = rest.size();
            m_entry.hasTranslation = true;
            m_entry.translations.append(QString());
            into = &m_entry.translations.last(), at = after;
        } else if (rest.startsWith(QLatin1Char('"')) && m_last) {
            into = m_last;
        } else {
            fail(QStringLiteral("PO-format error in line %1: '%2'").arg(m_line).arg(line));
            continue;
        }
        m_entry.obsolete = obsolete;
        if (strings(rest, at, into))
            m_last = into;
        else
            m_last = nullptr;
    }
    finish();
    if (!m_errors.isEmpty()) {
        *error = m_errors.join(QLatin1Char('\n'));
        return false;
    }

    // The header first: whether msgctxt holds contexts, and the languages.
    bool contexts = false;
    QStringList fields;
    for (const PoEntry &e : std::as_const(m_entries)) {
        if (!e.source.isEmpty() || e.obsolete)
            continue;
        if (!e.translatorComments.isEmpty()) {
            QStringList lines;
            for (const QString &c : e.translatorComments)
                lines.append(c.isEmpty() ? QStringLiteral("#") : QLatin1String("# ") + c);
            t->extras.append({QStringLiteral("po-header_comment"), lines.join(QLatin1Char('\n'))});
        }
        const QString header = e.translations.value(0);
        for (const QString &line : header.split(QLatin1Char('\n'), Qt::SkipEmptyParts)) {
            const qsizetype colon = line.indexOf(QLatin1Char(':'));
            if (colon < 0) {
                *error = QStringLiteral("Unexpected PO header format '%1'").arg(line);
                return false;
            }
            const QString field = line.left(colon).trimmed();
            const QString value = line.mid(colon + 1).trimmed();
            fields.append(field);
            if (field == QLatin1String("X-Language")) {
                t->language = value;
            } else if (field == QLatin1String("X-Source-Language")) {
                t->sourceLanguage = value;
            } else if (field == QLatin1String("X-Qt-Contexts")) {
                contexts = value == QLatin1String("true");
            } else if (field != QLatin1String("MIME-Version") && field != QLatin1String("Content-Type") &&
                       field != QLatin1String("Content-Transfer-Encoding") && field != QLatin1String("Plural-Forms")) {
                QString key = field.toLower();
                key.replace(QLatin1Char('-'), QLatin1Char('_'));
                t->extras.append({QLatin1String("po-header-") + key, value});
            }
        }
    }
    // The list of fields is kept when the file has some of its own: the others are written anyway.
    if (std::any_of(fields.cbegin(), fields.cend(), [](const QString &f) {
            return !QStringList{QStringLiteral("MIME-Version"),
                                QStringLiteral("Content-Type"),
                                QStringLiteral("Content-Transfer-Encoding"),
                                QStringLiteral("Plural-Forms"),
                                QStringLiteral("X-Language"),
                                QStringLiteral("X-Source-Language"),
                                QStringLiteral("X-Qt-Contexts")}
                        .contains(f);
        }))
        t->extras.append({QStringLiteral("po-headers"), fields.join(QLatin1Char(','))});
    if (t->language.isEmpty())
        t->language = languageFromFileName(fileName, true);

    const auto unescape = [](const QString &s) {
        QString out;
        for (qsizetype i = 0; i < s.size(); ++i) {
            if (s.at(i) == QLatin1Char('~') && i + 1 < s.size())
                ++i;
            out += s.at(i);
        }
        return out;
    };
    for (const PoEntry &e : std::as_const(m_entries)) {
        if (e.source.isEmpty() && !e.obsolete)
            continue;
        Message m;
        if (e.hasContext) {
            if (contexts) {
                qsizetype bar = -1;
                for (qsizetype i = 0; i < e.context.size(); ++i) {
                    if (e.context.at(i) == QLatin1Char('~'))
                        ++i;
                    else if (e.context.at(i) == QLatin1Char('|')) {
                        bar = i;
                        break;
                    }
                }
                if (bar < 0) {
                    m.comment = unescape(e.context);
                } else {
                    m.context = unescape(e.context.left(bar));
                    m.comment = unescape(e.context.mid(bar + 1));
                }
            } else {
                m.comment = e.context;
            }
        }
        m.sourceText = e.source;
        m.id = e.id;
        m.extraComment = e.extraComment;
        m.translatorComment = e.translatorComments.join(QLatin1Char('\n'));
        if (e.hasOldContext)
            m.oldComment = e.oldContext;
        if (e.hasOldSource)
            m.oldSourceText = e.oldSource;
        if (e.hasOldPlural)
            m.extras.append({QStringLiteral("po-old_msgid_plural"), e.oldPlural});
        m.plural = e.hasPlural;
        if (e.hasPlural && e.plural != e.source)
            m.extras.append({QStringLiteral("po-msgid_plural"), e.plural});
        for (QString translation : e.translations) {
            translation.replace(QChar(kPoVariantSeparator), QChar(kVariantSeparator));
            m.translations.append(translation);
        }
        if (m.translations.isEmpty())
            m.translations.append(QString());
        QStringList references;
        for (const QString &ref : e.references) {
            const qsizetype colon = ref.lastIndexOf(QLatin1Char(':'));
            bool ok = false;
            const int line = colon > 0 ? ref.mid(colon + 1).toInt(&ok) : 0;
            if (ok)
                m.locations.append({ref.left(colon), line});
            else
                references.append(ref);
        }
        if (!references.isEmpty())
            m.extras.append({QStringLiteral("po-references"), references.join(QLatin1Char(' '))});
        bool fuzzy = false;
        QStringList flags;
        for (const QString &flag : e.flags) {
            if (flag == QLatin1String("fuzzy"))
                fuzzy = true;
            else if (flag != QLatin1String("qt-format"))
                flags.append(flag);
        }
        if (!flags.isEmpty())
            m.extras.append({QStringLiteral("po-flags"), flags.join(QLatin1String(", "))});
        if (e.obsolete)
            m.type = fuzzy ? Message::Type::Obsolete : Message::Type::Vanished;
        else if (fuzzy || m.isTranslationEmpty())
            m.type = Message::Type::Unfinished;
        else
            m.type = Message::Type::Finished;
        if (!m.locations.isEmpty())
            t->locations = LocationMode::Absolute;
        t->messages.append(m);
    }
    return true;
}

} // namespace

bool readPo(const QByteArray &data, const QString &fileName, Translator *translator, QString *error) {
    return PoReader(data).read(translator, fileName, error);
}

} // namespace NtLinguist
