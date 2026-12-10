// MIT License - see LICENSE
//
// Reads TS files, the XML format of the Qt Linguist Manual ("Qt Linguist Manual: TS File Format").

#include "translator.h"

#include <QtCore/qhash.h>
#include <QtCore/qxmlstream.h>

#include <vector>

namespace NtLinguist {

bool Message::isTranslationEmpty() const {
    for (const QString &t : translations)
        if (!t.isEmpty())
            return false;
    return true;
}

namespace {

// The value of <byte value="..."/>: "x9" is hexadecimal, "9" decimal. A null character is dropped, as lupdate drops it.
QString byteValue(QStringView value) {
    bool ok = false;
    const uint code = value.startsWith(u'x') ? value.mid(1).toUInt(&ok, 16) : value.toUInt(&ok, 10);
    return ok && code != 0 ? QString(QChar(static_cast<char16_t>(code))) : QString();
}

// An extra element given twice keeps its last value.
void setExtra(QList<std::pair<QString, QString>> *extras, const QString &name, const QString &value) {
    for (auto &extra : *extras) {
        if (extra.first == name) {
            extra.second = value;
            return;
        }
    }
    extras->append({name, value});
}

class TsReader {
public:
    explicit TsReader(const QByteArray &data) : r(data) {}

    bool read(Translator *t, QString *error) {
        while (!r.atEnd()) {
            r.readNext();
            if (r.isStartElement()) {
                if (r.name() != u"TS") {
                    r.raiseError(QStringLiteral("Unexpected tag <%1>").arg(r.name().toString()));
                    break;
                }
                readTs(t);
            }
        }
        if (r.hasError()) {
            if (error)
                *error = QStringLiteral("%1 at line %2, column %3")
                             .arg(r.errorString())
                             .arg(r.lineNumber())
                             .arg(r.columnNumber());
            return false;
        }
        return true;
    }

private:
    QXmlStreamReader r;
    Translator *translator = nullptr;
    QString currentFile; // of the last location read
    QString firstFile;   // of the first location of the last message that had one
    QHash<QString, int> relativeBase;

    // The text of the current element up to its end, with <byte/> elements as their characters.
    QString text() {
        QString out;
        while (!r.atEnd()) {
            r.readNext();
            if (r.isCharacters()) {
                out += r.text().toString();
            } else if (r.isStartElement()) {
                if (r.name() == u"byte")
                    out += byteValue(r.attributes().value(u"value"));
                r.skipCurrentElement();
            } else if (r.isEndElement()) {
                break;
            }
        }
        return out;
    }

    // The text of a <translation> or <numerusform>: its <lengthvariant>s joined, if it has variants.
    QString variantText() {
        if (r.attributes().value(u"variants") != u"yes")
            return text();
        QStringList variants;
        while (r.readNextStartElement()) {
            if (r.name() == u"lengthvariant")
                variants.append(text());
            else
                r.skipCurrentElement();
        }
        return variants.join(QChar(kVariantSeparator));
    }

    void readTs(Translator *t) {
        translator = t;
        const QXmlStreamAttributes a = r.attributes();
        t->language = a.value(u"language").toString();
        t->sourceLanguage = a.value(u"sourcelanguage").toString();
        while (r.readNextStartElement()) {
            if (r.name() == u"context") {
                readContext(t);
            } else if (r.name() == u"dependencies") {
                while (r.readNextStartElement()) {
                    if (r.name() == u"dependency")
                        t->dependencies.append(r.attributes().value(u"catalog").toString());
                    r.skipCurrentElement();
                }
            } else if (r.name().startsWith(u"extra-")) {
                const QString key = r.name().mid(6).toString();
                setExtra(&t->extras, key, text());
            } else {
                r.skipCurrentElement();
            }
        }
    }

    void readContext(Translator *t) {
        QString name;
        while (r.readNextStartElement()) {
            if (r.name() == u"name") {
                name = text();
            } else if (r.name() == u"message") {
                Message m;
                m.context = name;
                readMessage(&m);
                t->messages.append(std::move(m));
            } else {
                r.skipCurrentElement(); // <comment> of the context, <encoding>
            }
        }
    }

    // A <location> without a file name is in the file of the one before it in its message, or for the first, in the
    // file of the first location of the message before. A relative line ("+3", "-1") counts from
    // the previous relative line of its file. A location without a line has line -1.
    void readLocation(Message *m) {
        const QXmlStreamAttributes a = r.attributes();
        const QString fileName = a.value(u"filename").toString();
        if (!fileName.isEmpty())
            currentFile = fileName;
        else
            translator->locations = LocationMode::Relative; // only relative locations leave out the file name
        const QStringView line = a.value(u"line");
        bool ok = false;
        int number = line.toInt(&ok);
        if (!ok) {
            m->locations.append({currentFile, -1});
            return;
        }
        if (line.startsWith(u'+') || line.startsWith(u'-')) {
            number += relativeBase.value(currentFile);
            relativeBase.insert(currentFile, number);
            translator->locations = LocationMode::Relative;
        } else if (translator->locations == LocationMode::None) {
            translator->locations = LocationMode::Absolute;
        }
        m->locations.append({currentFile, number});
    }

    void readMessage(Message *m) {
        m->lineNumber = static_cast<int>(r.lineNumber());
        const QXmlStreamAttributes a = r.attributes();
        m->id = a.value(u"id").toString();
        m->plural = a.value(u"numerus") == u"yes";
        currentFile = firstFile;
        while (r.readNextStartElement()) {
            const QStringView n = r.name();
            if (n == u"source") {
                m->sourceText = text();
            } else if (n == u"oldsource") {
                m->oldSourceText = text();
            } else if (n == u"comment") {
                m->comment = text();
            } else if (n == u"oldcomment") {
                m->oldComment = text();
            } else if (n == u"extracomment") {
                m->extraComment = text();
            } else if (n == u"translatorcomment") {
                m->translatorComment = text();
            } else if (n == u"userdata") {
                m->userData = text();
            } else if (n == u"location") {
                readLocation(m);
                r.skipCurrentElement();
            } else if (n == u"translation") {
                const QXmlStreamAttributes attributes = r.attributes();
                const QStringView type = attributes.value(u"type");
                if (type == u"unfinished")
                    m->type = Message::Type::Unfinished;
                else if (type == u"vanished")
                    m->type = Message::Type::Vanished;
                else if (type == u"obsolete")
                    m->type = Message::Type::Obsolete;
                if (m->plural) {
                    while (r.readNextStartElement()) {
                        if (r.name() == u"numerusform")
                            m->translations.append(variantText());
                        else
                            r.skipCurrentElement();
                    }
                } else {
                    m->translations = QStringList{variantText()};
                }
            } else if (n.startsWith(u"extra-")) {
                setExtra(&m->extras, n.mid(6).toString(), text());
            } else {
                r.skipCurrentElement();
            }
        }
        if (m->translations.isEmpty())
            m->translations.append(QString());
        if (!m->locations.isEmpty())
            firstFile = m->locations.constFirst().fileName;
    }
};

} // namespace

QStringList dropDuplicates(Translator *translator) {
    // A message repeats an earlier one if its id was seen, or else if its context, source text and disambiguation were
    // and one of the two has no id.
    struct Original {
        qsizetype index = 0;
        QList<int> sameId;   // lines of the messages with its id
        QList<int> sameText; // lines of those with its text
    };
    std::vector<Original> originals; // in the order of the file
    QHash<QString, std::size_t> ids;
    QHash<QString, std::vector<std::size_t>> texts;
    QList<Message> kept;
    kept.reserve(translator->messages.size());
    std::vector<bool> keep(static_cast<std::size_t>(translator->messages.size()), true);
    for (qsizetype i = 0; i < translator->messages.size(); ++i) {
        const Message &m = translator->messages.at(i);
        // The disambiguation of an empty source text (a TRANSLATOR comment's message) does not count.
        const QString text =
            m.context + QChar(0) + m.sourceText + QChar(0) + (m.sourceText.isEmpty() ? QString() : m.comment);
        std::size_t original = 0;
        bool repeated = false, byId = false;
        if (!m.id.isEmpty() && ids.contains(m.id)) {
            original = ids.value(m.id);
            repeated = byId = true;
        } else {
            // Two messages with different ids are never the same; otherwise their text decides.
            for (const std::size_t candidate : texts.value(text)) {
                if (m.id.isEmpty() || translator->messages.at(originals[candidate].index).id.isEmpty()) {
                    original = candidate;
                    repeated = true;
                    break;
                }
            }
        }
        if (repeated) {
            Original &o = originals[original];
            (byId ? o.sameId : o.sameText).append(m.lineNumber);
            keep[static_cast<std::size_t>(i)] = false;
            // An untranslated message takes the translation of its repetition, and keeps its type.
            Message &first = translator->messages[o.index];
            if (first.isTranslationEmpty() && !m.isTranslationEmpty())
                first.translations = m.translations;
            if (first.id.isEmpty() && !m.id.isEmpty()) { // and an id, if it has none
                first.id = m.id;
                ids.insert(m.id, original);
            }
            continue;
        }
        originals.push_back({i, {}, {}});
        if (!m.id.isEmpty())
            ids.insert(m.id, originals.size() - 1);
        texts[text].push_back(originals.size() - 1);
    }
    QStringList byIds, byTexts;
    for (const Original &o : originals) {
        const Message &m = translator->messages.at(o.index);
        const QString lines = QStringLiteral("* Line in .ts file: %1\n").arg(m.lineNumber);
        if (!o.sameId.isEmpty()) {
            QString report = QStringLiteral("* ID: %1\n").arg(m.id) + lines;
            for (const int line : o.sameId)
                report += QStringLiteral("* Duplicate at line: %1\n").arg(line);
            byIds.append(report);
        }
        if (!o.sameText.isEmpty()) {
            QString report = QStringLiteral("* Context: %1\n* Source: %2\n").arg(m.context, m.sourceText);
            if (!m.comment.isEmpty())
                report += QStringLiteral("* Comment: %1\n").arg(m.comment);
            report += lines;
            for (const int line : o.sameText)
                report += QStringLiteral("* Duplicate at line: %1\n").arg(line);
            byTexts.append(report);
        }
    }
    for (qsizetype i = 0; i < translator->messages.size(); ++i)
        if (keep[static_cast<std::size_t>(i)])
            kept.append(std::move(translator->messages[i]));
    translator->messages = std::move(kept);
    return byIds + byTexts;
}

bool readTs(const QByteArray &data, Translator *translator, QString *error) {
    *translator = Translator();
    return TsReader(data).read(translator, error);
}

} // namespace NtLinguist
