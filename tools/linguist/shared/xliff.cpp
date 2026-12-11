// MIT License - see LICENSE
//
// XLIFF 1.2 files, as lconvert writes them: a <file> for each source file (the first location of a message), a
// <group> for each context in it, a <trans-unit> for each message (a group of them for a plural message), and the
// TS file's extras in the trolltech namespace.

#include "translator.h"

#include <QtCore/qxmlstream.h>

#include <algorithm>
#include <utility>
#include <vector>

namespace NtLinguist {

namespace {

// lconvert joins the length variants of a translation with this character, as in a PO file.
constexpr char16_t kXliffVariantSeparator = 0x2762;

class XliffWriter {
public:
    explicit XliffWriter(const Translator &t) : m_t(t) {}
    QByteArray write();

private:
    QString text(const QString &s); // escaped, control characters as lconvert writes them
    void line(int depth, const QString &s) { m_out += QString(depth * 2, QLatin1Char(' ')) + s + QLatin1Char('\n'); }
    void details(int depth, const Message &m, const QString &file, bool extras);
    void unit(int depth, const Message &m, const QString &file);

    const Translator &m_t;
    QString m_out;
    int m_placeholders = 0;
    int m_units = 0;
};

QString XliffWriter::text(const QString &s) {
    QString out;
    for (const QChar c : s) {
        switch (c.unicode()) {
        case '&':
            out += QLatin1String("&amp;");
            break;
        case '<':
            out += QLatin1String("&lt;");
            break;
        case '>':
            out += QLatin1String("&gt;");
            break;
        case '"':
            out += QLatin1String("&quot;");
            break;
        case '\'':
            out += QLatin1String("&apos;");
            break;
        case '\t':
        case '\n':
        case '\r':
            out += c;
            break;
        case '\a':
        case '\b':
        case '\v':
        case '\f': {
            const char *type = c == QLatin1Char('\a')   ? "bel"
                               : c == QLatin1Char('\b') ? "bs"
                               : c == QLatin1Char('\v') ? "vt"
                                                        : "ff";
            const char letter = c == QLatin1Char('\a')   ? 'a'
                                : c == QLatin1Char('\b') ? 'b'
                                : c == QLatin1Char('\v') ? 'v'
                                                         : 'f';
            out += QStringLiteral("<ph id=\"ph%1\" ctype=\"x-ch-%2\">\\%3</ph>")
                       .arg(++m_placeholders)
                       .arg(QLatin1String(type))
                       .arg(QLatin1Char(letter));
            break;
        }
        default:
            if (c.unicode() < 0x20)
                out += QStringLiteral("&#x%1;").arg(c.unicode(), 0, 16);
            else
                out += c;
        }
    }
    return out;
}

// The locations, the disambiguations, the extras and the comments of `m`, in the unit of `file`.
void XliffWriter::details(int depth, const Message &m, const QString &file, bool extras) {
    // When the first location has no line, lconvert writes none of them.
    const bool locations = !m.locations.isEmpty() && m.locations.constFirst().line >= 0;
    for (const Location &l : locations ? m.locations : QList<Location>()) {
        QString group = QStringLiteral("<context-group purpose=\"location\">");
        if (l.fileName != file)
            group += QStringLiteral("<context context-type=\"sourcefile\">") + text(l.fileName) +
                     QLatin1String("</context>");
        group += QStringLiteral("<context context-type=\"linenumber\">%1</context></context-group>").arg(l.line);
        line(depth, group);
    }
    if (!m.comment.isEmpty())
        line(depth, QStringLiteral("<context-group><context context-type=\"x-gettext-msgctxt\">") + text(m.comment) +
                        QLatin1String("</context></context-group>"));
    if (!m.oldComment.isEmpty())
        line(depth, QStringLiteral("<context-group><context context-type=\"x-gettext-previous-msgctxt\">") +
                        text(m.oldComment) + QLatin1String("</context></context-group>"));
    if (extras) {
        QList<std::pair<QString, QString>> sorted = m.extras;
        std::stable_sort(sorted.begin(), sorted.end(), [](const auto &a, const auto &b) { return a.first < b.first; });
        for (const auto &e : std::as_const(sorted)) {
            if ((m.plural && e.first == QLatin1String("po-msgid_plural")) ||
                e.first == QLatin1String("po-old_msgid_plural"))
                continue; // the source text of the other forms, and the previous one: written as units
            line(depth, QStringLiteral("<trolltech:%1>%2</trolltech:%1>").arg(e.first, text(e.second)));
        }
    }
    if (!m.extraComment.isEmpty())
        line(depth, QStringLiteral("<note annotates=\"source\" from=\"developer\">") + text(m.extraComment) +
                        QLatin1String("</note>"));
    if (!m.translatorComment.isEmpty())
        line(depth,
             QStringLiteral("<note from=\"translator\">") + text(m.translatorComment) + QLatin1String("</note>"));
}

void XliffWriter::unit(int depth, const Message &m, const QString &file) {
    const bool old = m.type == Message::Type::Obsolete || m.type == Message::Type::Vanished;
    const bool approved = m.type == Message::Type::Finished || m.type == Message::Type::Vanished;
    const QString id = m.id.isEmpty() ? QStringLiteral("_msg%1").arg(++m_units) : m.id;
    const auto target = [&](const QString &translation) {
        QString t = translation;
        t.replace(QChar(kVariantSeparator), QChar(kXliffVariantSeparator));
        const bool review = m.type == Message::Type::Unfinished && !t.isEmpty();
        return QStringLiteral("<target xml:space=\"preserve\"%1>")
                   .arg(review ? QStringLiteral(" state=\"needs-review-translation\"") : QString()) +
               text(t) + QLatin1String("</target>");
    };
    const QString source = QStringLiteral("<source xml:space=\"preserve\">");
    QString oldPlural;
    for (const auto &e : m.extras) {
        if (e.first == QLatin1String("po-old_msgid_plural"))
            oldPlural = e.second;
    }
    // The translation, or the previous source texts with it, which lconvert then writes there only.
    const auto translation = [&](int d, const QString &t, bool first) {
        const bool previous = first && !m.oldSourceText.isEmpty();
        const bool previousPlural = first && !oldPlural.isEmpty();
        if (!previous && !previousPlural) {
            line(d, target(t));
            return;
        }
        line(d, QStringLiteral("<alt-trans>"));
        if (previous)
            line(d + 1, source + text(m.oldSourceText) + QLatin1String("</source>"));
        else
            line(d + 1, QStringLiteral("<source xml:space=\"preserve\" trolltech:plural=\"yes\">") + text(oldPlural) +
                            QLatin1String("</source>"));
        line(d + 1, target(t));
        line(d, QStringLiteral("</alt-trans>"));
        if (previous && previousPlural) {
            line(d, QStringLiteral("<alt-trans>"));
            line(d + 1, source + text(oldPlural) + QLatin1String("</source>"));
            line(d + 1, QStringLiteral("<target restype=\"x-dummy\"/>"));
            line(d, QStringLiteral("</alt-trans>"));
        }
    };
    if (!m.plural) {
        line(depth, QStringLiteral("<trans-unit id=\"%1\"%2%3>")
                        .arg(text(id), old ? QStringLiteral(" translate=\"no\"") : QString(),
                             approved ? QStringLiteral(" approved=\"yes\"") : QString()));
        line(depth + 1, source + text(m.sourceText) + QLatin1String("</source>"));
        translation(depth + 1, m.translations.value(0), true);
        details(depth + 1, m, file, true);
        line(depth, QStringLiteral("</trans-unit>"));
        return;
    }
    line(depth, QStringLiteral("<group restype=\"x-gettext-plurals\"%1%2>")
                    .arg(m.id.isEmpty() ? QString() : QStringLiteral(" id=\"%1\"").arg(text(m.id)),
                         old ? QStringLiteral(" translate=\"no\"") : QString()));
    details(depth + 1, m, file, true);
    QString plural;
    for (const auto &e : m.extras) {
        if (e.first == QLatin1String("po-msgid_plural"))
            plural = e.second;
    }
    if (plural.isEmpty())
        plural = m.sourceText;
    for (qsizetype i = 0; i < std::max<qsizetype>(m.translations.size(), 1); ++i) {
        line(depth + 1, QStringLiteral("<trans-unit id=\"%1[%2]\"%3>")
                            .arg(text(id))
                            .arg(i)
                            .arg(approved ? QStringLiteral(" approved=\"yes\"") : QString()));
        line(depth + 2, source + text(i == 0 ? m.sourceText : plural) + QLatin1String("</source>"));
        translation(depth + 2, m.translations.value(i), i == 0);
        line(depth + 1, QStringLiteral("</trans-unit>"));
    }
    line(depth, QStringLiteral("</group>"));
}

QByteArray XliffWriter::write() {
    m_out = QStringLiteral("<?xml version=\"1.0\" encoding=\"utf-8\"?>\n"
                           "<xliff version=\"1.2\" xmlns=\"urn:oasis:names:tc:xliff:document:1.2\" "
                           "xmlns:trolltech=\"urn:trolltech:names:ts:document:1.0\">\n");
    QList<std::pair<QString, QString>> extras = m_t.extras;
    std::stable_sort(extras.begin(), extras.end(), [](const auto &a, const auto &b) { return a.first < b.first; });
    for (const auto &e : std::as_const(extras))
        line(1, QStringLiteral("<trolltech:%1>%2</trolltech:%1>").arg(e.first, text(e.second)));

    // The messages by file, in the order each file first comes, then by context in the same way.
    struct Context {
        QString name;
        std::vector<const Message *> messages;
    };
    struct File {
        QString name;
        std::vector<Context> contexts;
    };
    std::vector<File> files;
    for (const Message &m : m_t.messages) {
        QString file;
        if (!m.locations.isEmpty())
            file = m.locations.constFirst().fileName;
        else if (m.type == Message::Type::Obsolete)
            file = QStringLiteral("Obsolete_PO_entries");
        auto f = std::find_if(files.begin(), files.end(), [&](const File &x) { return x.name == file; });
        if (f == files.end())
            f = files.insert(files.end(), File{file, {}});
        auto c =
            std::find_if(f->contexts.begin(), f->contexts.end(), [&](const Context &x) { return x.name == m.context; });
        if (c == f->contexts.end())
            c = f->contexts.insert(f->contexts.end(), Context{m.context, {}});
        c->messages.push_back(&m);
    }
    const auto language = [](QString l) { return l.replace(QLatin1Char('_'), QLatin1Char('-')); };
    const QString source = m_t.sourceLanguage.isEmpty() ? QStringLiteral("en") : language(m_t.sourceLanguage);
    for (const File &f : files) {
        const qsizetype dot = f.name.lastIndexOf(QLatin1Char('.'));
        const QString suffix = dot >= 0 ? f.name.mid(dot + 1) : QString();
        QString type = QStringLiteral("plaintext");
        if (QStringList{QStringLiteral("cpp"), QStringLiteral("cxx"), QStringLiteral("hpp"), QStringLiteral("hxx"),
                        QStringLiteral("c++")}
                .contains(suffix))
            type = QStringLiteral("cpp");
        else if (QStringList{QStringLiteral("c"), QStringLiteral("h"), QStringLiteral("cc"), QStringLiteral("hh"),
                             QStringLiteral("ch")}
                     .contains(suffix))
            type = QStringLiteral("c");
        else if (suffix == QLatin1String("ui"))
            type = QStringLiteral("x-trolltech-designer-ui");
        line(1, QStringLiteral("<file original=\"%1\" datatype=\"%2\" source-language=\"%3\" "
                               "target-language=\"%4\"><body>")
                    .arg(text(f.name), type, text(source), text(language(m_t.language))));
        for (const Context &c : f.contexts) {
            int depth = 2;
            if (!c.name.isEmpty()) {
                line(2, QStringLiteral("<group restype=\"x-trolltech-linguist-context\" resname=\"%1\">")
                            .arg(text(c.name)));
                depth = 3;
            }
            for (const Message *m : c.messages)
                unit(depth, *m, f.name);
            if (!c.name.isEmpty())
                line(2, QStringLiteral("</group>"));
        }
        line(1, QStringLiteral("</body></file>"));
    }
    m_out += QLatin1String("</xliff>\n");
    return m_out.toUtf8();
}

} // namespace

QByteArray writeXliff(const Translator &translator) { return XliffWriter(translator).write(); }

namespace {

const QLatin1String kTrolltech("urn:trolltech:names:ts:document:1.0");

class XliffReader {
public:
    explicit XliffReader(const QByteArray &data) : r(data) {}
    bool read(Translator *t, QString *error);

private:
    // The text of the current element up to its end, with lconvert's placeholders as their characters.
    QString text();
    void readBody(Translator *t, const QString &context);
    void readDetail(Message *m); // a context-group, note or extra of a unit or a plural group
    void readUnit(Message *m, bool form);
    static QString translation(QString t) {
        t.replace(QChar(kXliffVariantSeparator), QChar(kVariantSeparator));
        return t;
    }

    QXmlStreamReader r;
    QString m_file;
};

QString XliffReader::text() {
    QString out;
    while (!r.atEnd()) {
        r.readNext();
        if (r.isCharacters()) {
            out += r.text().toString();
        } else if (r.isStartElement()) {
            const QString type = r.attributes().value(u"ctype").toString(); // before the reader moves on
            const QString inner = text();
            if (type == u"x-ch-bel")
                out += QLatin1Char('\a');
            else if (type == u"x-ch-bs")
                out += QLatin1Char('\b');
            else if (type == u"x-ch-vt")
                out += QLatin1Char('\v');
            else if (type == u"x-ch-ff")
                out += QLatin1Char('\f');
            else
                out += inner;
        } else if (r.isEndElement()) {
            break;
        }
    }
    return out;
}

void XliffReader::readDetail(Message *m) {
    if (r.namespaceUri() == kTrolltech) {
        const QString name = r.name().toString();
        m->extras.append({name, text()});
    } else if (r.name() == u"context-group") {
        const bool location = r.attributes().value(u"purpose") == u"location";
        Location l{m_file, -1};
        while (r.readNextStartElement()) {
            const QString type = r.attributes().value(u"context-type").toString();
            const QString value = text();
            if (type == QLatin1String("sourcefile"))
                l.fileName = value;
            else if (type == QLatin1String("linenumber"))
                l.line = value.toInt();
            else if (type == QLatin1String("x-gettext-msgctxt"))
                m->comment = value;
            else if (type == QLatin1String("x-gettext-previous-msgctxt"))
                m->oldComment = value;
        }
        if (location)
            m->locations.append(l);
    } else if (r.name() == u"note") {
        const bool developer = r.attributes().value(u"from") == u"developer";
        (developer ? m->extraComment : m->translatorComment) = text();
    } else {
        r.skipCurrentElement();
    }
}

// Reads a trans-unit into *m: a message, or with `form` one form of the plural message *m.
void XliffReader::readUnit(Message *m, bool form) {
    while (r.readNextStartElement()) {
        if (r.name() == u"source" && r.namespaceUri() != kTrolltech) {
            const QString source = text();
            if (!form || m->translations.isEmpty())
                m->sourceText = source;
            else if (source != m->sourceText && m->translations.size() == 1)
                m->extras.append({QStringLiteral("po-msgid_plural"), source});
        } else if (r.name() == u"target") {
            m->translations.append(translation(text()));
        } else if (r.name() == u"alt-trans") {
            while (r.readNextStartElement()) {
                if (r.name() == u"source") {
                    const bool plural = r.attributes().value(kTrolltech, u"plural") == u"yes";
                    const QString old = text();
                    if (plural)
                        m->extras.append({QStringLiteral("po-old_msgid_plural"), old});
                    else if (m->oldSourceText.isEmpty())
                        m->oldSourceText = old;
                    else
                        m->extras.append({QStringLiteral("po-old_msgid_plural"), old});
                } else if (r.name() == u"target" && r.attributes().value(u"restype") != u"x-dummy") {
                    m->translations.append(translation(text()));
                } else {
                    r.skipCurrentElement();
                }
            }
        } else {
            readDetail(m);
        }
    }
}

void XliffReader::readBody(Translator *t, const QString &context) {
    while (r.readNextStartElement()) {
        const QXmlStreamAttributes a = r.attributes();
        const auto type = [&](Message *m, bool approved) {
            if (a.value(u"translate") == u"no")
                m->type = approved ? Message::Type::Vanished : Message::Type::Obsolete;
            else
                m->type = approved ? Message::Type::Finished : Message::Type::Unfinished;
        };
        const auto id = [](const QString &value) {
            return value.startsWith(QLatin1String("_msg")) ? QString() : value; // lconvert's own numbering
        };
        if (r.name() == u"group" && a.value(u"restype") == u"x-gettext-plurals") {
            Message m;
            m.context = context;
            m.plural = true;
            m.id = id(a.value(u"id").toString());
            bool approved = false;
            while (r.readNextStartElement()) {
                if (r.name() == u"trans-unit") {
                    if (m.translations.isEmpty())
                        approved = r.attributes().value(u"approved") == u"yes";
                    readUnit(&m, true);
                } else {
                    readDetail(&m);
                }
            }
            type(&m, approved);
            if (m.locations.isEmpty() && !m_file.isEmpty())
                m.locations.append({m_file, -1});
            t->messages.append(m);
        } else if (r.name() == u"group") {
            const QString name =
                a.value(u"restype") == u"x-trolltech-linguist-context" ? a.value(u"resname").toString() : context;
            readBody(t, name);
        } else if (r.name() == u"trans-unit") {
            Message m;
            m.context = context;
            m.id = id(a.value(u"id").toString());
            readUnit(&m, false);
            if (m.locations.isEmpty() && !m_file.isEmpty())
                m.locations.append({m_file, -1}); // the file it is in, without a line
            if (m.translations.isEmpty())
                m.translations.append(QString());
            type(&m, a.value(u"approved") == u"yes");
            t->messages.append(m);
        } else {
            r.skipCurrentElement();
        }
    }
}

bool XliffReader::read(Translator *t, QString *error) {
    const auto language = [](QString l) { return l.replace(QLatin1Char('-'), QLatin1Char('_')); };
    if (r.readNextStartElement() && r.name() == u"xliff") {
        bool first = true;
        while (r.readNextStartElement()) {
            if (r.namespaceUri() == kTrolltech) {
                const QString name = r.name().toString();
                t->extras.append({name, text()});
            } else if (r.name() == u"file") {
                const QXmlStreamAttributes a = r.attributes();
                m_file = a.value(u"original").toString();
                if (first) {
                    t->sourceLanguage = language(a.value(u"source-language").toString());
                    if (t->sourceLanguage == QLatin1String("en"))
                        t->sourceLanguage.clear(); // what lconvert writes for none
                    t->language = language(a.value(u"target-language").toString());
                    first = false;
                }
                while (r.readNextStartElement()) {
                    if (r.name() == u"body")
                        readBody(t, QString());
                    else
                        r.skipCurrentElement();
                }
            } else {
                r.skipCurrentElement();
            }
        }
    }
    if (r.hasError()) {
        *error = QStringLiteral("XML error: Parse error at line %1, column %2 (%3).\n")
                     .arg(r.lineNumber())
                     .arg(r.columnNumber())
                     .arg(r.errorString());
        return false;
    }
    for (const Message &m : std::as_const(t->messages)) {
        if (!m.locations.isEmpty())
            t->locations = LocationMode::Absolute;
    }
    return true;
}

} // namespace

bool readXliff(const QByteArray &data, Translator *translator, QString *error) {
    return XliffReader(data).read(translator, error);
}

} // namespace NtLinguist
