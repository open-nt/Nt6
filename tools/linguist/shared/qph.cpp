// MIT License - see LICENSE
//
// Qt Linguist phrase books (.qph), as lconvert writes and reads them: a <phrase> for each message, with its source
// text, its translation (the plural forms joined with '@') and its disambiguation as the <definition>.

#include "translator.h"

#include <QtCore/qxmlstream.h>

namespace NtLinguist {

namespace {

// lconvert joins the length variants of a translation with this character, as in a PO file.
constexpr char16_t kQphVariantSeparator = 0x2762;

QString escape(const QString &s) {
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
        default:
            if (c.unicode() < 0x20)
                out += QStringLiteral("&#%1;").arg(c.unicode());
            else
                out += c;
        }
    }
    return out;
}

} // namespace

QByteArray writeQph(const Translator &t) {
    QString out = QStringLiteral("<!DOCTYPE QPH>\n<QPH");
    if (!t.language.isEmpty())
        out += QStringLiteral(" language=\"%1\"").arg(escape(t.language));
    if (!t.sourceLanguage.isEmpty())
        out += QStringLiteral(" sourcelanguage=\"%1\"").arg(escape(t.sourceLanguage));
    out += QLatin1String(">\n");
    for (const Message &m : t.messages) {
        QString target = m.translations.join(QLatin1Char('@'));
        target.replace(QChar(kVariantSeparator), QChar(kQphVariantSeparator));
        out += QLatin1String("<phrase>\n    <source>") + escape(m.sourceText) +
               QLatin1String("</source>\n    <target>") + escape(target) + QLatin1String("</target>\n");
        if (!m.comment.isEmpty())
            out += QLatin1String("    <definition>") + escape(m.comment) + QLatin1String("</definition>\n");
        out += QLatin1String("</phrase>\n");
    }
    out += QLatin1String("</QPH>\n");
    return out.toUtf8();
}

bool readQph(const QByteArray &data, Translator *translator, QString *error) {
    QXmlStreamReader r(data);
    if (r.readNextStartElement() && r.name() == u"QPH") {
        translator->language = r.attributes().value(u"language").toString();
        translator->sourceLanguage = r.attributes().value(u"sourcelanguage").toString();
        while (r.readNextStartElement()) {
            if (r.name() != u"phrase") {
                r.skipCurrentElement();
                continue;
            }
            Message m;
            m.type = Message::Type::Unfinished;
            QString target;
            while (r.readNextStartElement()) {
                if (r.name() == u"source")
                    m.sourceText = r.readElementText();
                else if (r.name() == u"target")
                    target = r.readElementText();
                else if (r.name() == u"definition")
                    m.comment = r.readElementText();
                else
                    r.skipCurrentElement();
            }
            if (r.hasError())
                break;
            target.replace(QChar(kQphVariantSeparator), QChar(kVariantSeparator));
            m.translations.append(target);
            translator->messages.append(m);
        }
    }
    // As lconvert does, an XML error ends the phrase book without a message: the phrases before it are kept.
    Q_UNUSED(error);
    return true;
}

} // namespace NtLinguist
