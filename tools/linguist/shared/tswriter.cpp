// MIT License - see LICENSE
//
// Writes TS files the way lupdate and lconvert write them, so that a file kept in version control does not change when
// a project moves from one set of tools to the other.

#include "translator.h"

#include <QtCore/qhash.h>

#include <algorithm>
#include <vector>

namespace NtLinguist {

namespace {

// Text and message ids: the five XML entities, and control characters other than tab and newline as <byte/>.
void appendEscaped(QByteArray *out, QStringView text) {
    QString plain;
    const auto flush = [&] {
        if (!plain.isEmpty()) {
            out->append(plain.toUtf8());
            plain.clear();
        }
    };
    for (const QChar c : text) {
        switch (c.unicode()) {
        case u'&':
            plain += QLatin1String("&amp;");
            break;
        case u'<':
            plain += QLatin1String("&lt;");
            break;
        case u'>':
            plain += QLatin1String("&gt;");
            break;
        case u'"':
            plain += QLatin1String("&quot;");
            break;
        case u'\'':
            plain += QLatin1String("&apos;");
            break;
        case u'\t':
        case u'\n':
            plain += c;
            break;
        default:
            if (c.unicode() < 0x20) {
                flush();
                out->append("<byte value=\"x");
                out->append(QByteArray::number(c.unicode(), 16));
                out->append("\"/>");
            } else {
                plain += c;
            }
        }
    }
    flush();
}

QByteArray escaped(QStringView text) {
    QByteArray out;
    appendEscaped(&out, text);
    return out;
}

// <name>text</name> on a line of its own.
void appendElement(QByteArray *out, const char *indent, const char *name, QStringView text) {
    out->append(indent).append('<').append(name).append('>');
    appendEscaped(out, text);
    out->append("</").append(name).append(">\n");
}

// A translation or plural form: its length variants as <lengthvariant>s, one level deeper, if it has more than one.
void appendForm(QByteArray *out, const char *indent, const char *name, const QByteArray &attributes,
                const QString &form) {
    out->append(indent).append('<').append(name).append(attributes);
    if (!form.contains(QChar(kVariantSeparator))) {
        out->append('>');
        appendEscaped(out, form);
        out->append("</").append(name).append(">\n");
        return;
    }
    const QByteArray deeper = QByteArray(indent) + "    ";
    out->append(" variants=\"yes\">\n");
    for (const QString &variant : form.split(QChar(kVariantSeparator)))
        appendElement(out, deeper.constData(), "lengthvariant", variant);
    out->append(indent).append("</").append(name).append(">\n");
}

// Only text and message ids are escaped: lupdate writes the language, dependencies and file names as they are.
class TsWriter {
public:
    TsWriter(const Translator &t, const TsOptions &o) : translator(t), options(o) {}

    QByteArray write() {
        out = "<?xml version=\"1.0\" encoding=\"utf-8\"?>\n<!DOCTYPE TS>\n<TS version=\"2.1\"";
        if (!translator.language.isEmpty())
            out += " language=\"" + translator.language.toUtf8() + '"';
        if (!translator.sourceLanguage.isEmpty())
            out += " sourcelanguage=\"" + translator.sourceLanguage.toUtf8() + '"';
        out += ">\n";
        if (!translator.dependencies.isEmpty()) {
            out += "<dependencies>\n";
            for (const QString &dependency : translator.dependencies)
                out += "    <dependency catalog=\"" + dependency.toUtf8() + "\"/>\n";
            out += "</dependencies>\n";
        }
        appendExtras(translator.extras, "    ");
        forms = std::max(1, numerusFormCount(translator.language));
        for (const std::vector<const Message *> &context : contexts()) {
            out += "<context>\n";
            appendElement(&out, "    ", "name", context.front()->context);
            for (const Message *m : context)
                appendMessage(*m);
            out += "</context>\n";
        }
        out += "</TS>\n";
        return out;
    }

private:
    const Translator &translator;
    const TsOptions &options;
    QByteArray out;
    int forms = 1;
    QString lastFile;              // of the last location written, in relative mode
    QString firstFile;             // of the first location of the last message that had one
    QHash<QString, int> lastLines; // the last line written of each file, in relative mode

    // The messages by context: contexts in the order of their first message, or by name.
    std::vector<std::vector<const Message *>> contexts() const {
        std::vector<std::vector<const Message *>> grouped;
        QHash<QString, std::size_t> index;
        for (const Message &m : translator.messages) {
            // A message that is gone from the sources is kept only for its translation.
            const bool gone = m.type == Message::Type::Vanished || m.type == Message::Type::Obsolete;
            if (gone && m.translations.value(0).isEmpty())
                continue;
            const auto it = index.constFind(m.context);
            if (it == index.cend()) {
                index.insert(m.context, grouped.size());
                grouped.push_back({&m});
            } else {
                grouped[*it].push_back(&m);
            }
        }
        if (options.sortContexts)
            std::stable_sort(grouped.begin(), grouped.end(),
                             [](const auto &a, const auto &b) { return a.front()->context < b.front()->context; });
        if (options.sortMessages) {
            for (std::vector<const Message *> &context : grouped)
                std::stable_sort(context.begin(), context.end(),
                                 [](const Message *a, const Message *b) { return a->sourceText < b->sourceText; });
        }
        return grouped;
    }

    void appendExtras(QList<std::pair<QString, QString>> extras, const char *indent) {
        std::stable_sort(extras.begin(), extras.end(), [](const auto &a, const auto &b) { return a.first < b.first; });
        for (const auto &[name, value] : extras) {
            const QByteArray tag = "extra-" + name.toUtf8();
            appendElement(&out, indent, tag.constData(), value);
        }
    }

    void appendLocation(const Location &location) {
        if (location.line == -1) {
            lastFile = location.fileName;
            return;
        }
        out += "        <location";
        if (options.locations == LocationMode::Absolute) {
            out += " filename=\"" + location.fileName.toUtf8() + "\" line=\"" + QByteArray::number(location.line) +
                   "\"/>\n";
            return;
        }
        if (location.fileName != lastFile) {
            out += " filename=\"" + location.fileName.toUtf8() + '"';
            lastFile = location.fileName;
        }
        const int difference = location.line - lastLines.value(location.fileName);
        lastLines.insert(location.fileName, location.line);
        out += " line=\"" + QByteArray(difference < 0 ? "" : "+") + QByteArray::number(difference) + "\"/>\n";
    }

    void appendMessage(const Message &m) {
        out += "    <message";
        if (!m.id.isEmpty())
            out += " id=\"" + escaped(m.id) + '"';
        if (m.plural)
            out += " numerus=\"yes\"";
        out += ">\n";
        // A message whose first location has no file, which a TS file can say, shows none; lines of -1 are not shown.
        if (options.locations != LocationMode::None && !m.locations.isEmpty() &&
            !m.locations.constFirst().fileName.isEmpty()) {
            // A location gives its file name if it differs from that of the location before it in the message, or for
            // the first, from that of the first location of the message before.
            lastFile = firstFile;
            for (const Location &location : m.locations)
                appendLocation(location);
            firstFile = m.locations.constFirst().fileName;
        }
        appendElement(&out, "        ", "source", m.sourceText);
        if (!m.oldSourceText.isEmpty())
            appendElement(&out, "        ", "oldsource", m.oldSourceText);
        if (!m.comment.isEmpty())
            appendElement(&out, "        ", "comment", m.comment);
        if (!m.oldComment.isEmpty())
            appendElement(&out, "        ", "oldcomment", m.oldComment);
        if (!m.extraComment.isEmpty())
            appendElement(&out, "        ", "extracomment", m.extraComment);
        if (!m.translatorComment.isEmpty())
            appendElement(&out, "        ", "translatorcomment", m.translatorComment);
        QByteArray type;
        switch (m.type) {
        case Message::Type::Unfinished:
            type = " type=\"unfinished\"";
            break;
        case Message::Type::Vanished:
            type = " type=\"vanished\"";
            break;
        case Message::Type::Obsolete:
            type = " type=\"obsolete\"";
            break;
        case Message::Type::Finished:
            break;
        }
        if (m.plural) {
            out += "        <translation" + type + ">\n";
            QStringList all = m.translations.mid(0, forms); // as many forms as the language has
            while (all.size() < forms)
                all.append(QString());
            for (const QString &form : all)
                appendForm(&out, "            ", "numerusform", QByteArray(), form);
            out += "        </translation>\n";
        } else {
            appendForm(&out, "        ", "translation", type, m.translations.value(0));
        }
        appendExtras(m.extras, "        ");
        if (!m.userData.isEmpty())
            appendElement(&out, "        ", "userdata", m.userData);
        out += "    </message>\n";
    }
};

} // namespace

QByteArray writeTs(const Translator &translator, const TsOptions &options) {
    return TsWriter(translator, options).write();
}

} // namespace NtLinguist
