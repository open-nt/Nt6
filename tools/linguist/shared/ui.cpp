// MIT License - see LICENSE
//
// The .ui extractor of ntlupdate. What lupdate takes from a Qt Designer form, as observed:
//
// * every <string> element that is not notr="true" and has more than white space, with its comment, extracomment and
//   id attributes; the items of a <stringlist> take those attributes, and their line, from the <stringlist>;
// * the context is the text of the first <class> element (even one of a custom widget); strings that come before it
//   are left out; a string with an id has no context;
// * the line is the one the start tag ends on;
// * a form that is not well-formed gives no message at all.

#include "translator.h"

#include <QtCore/qfile.h>
#include <QtCore/qxmlstream.h>

namespace NtLinguist {

bool extractUi(const QString &fileName, Extraction *extraction, QString *error) {
    QFile f(fileName);
    if (!f.open(QIODevice::ReadOnly)) {
        if (error)
            *error = QStringLiteral("Cannot open %1: %2").arg(fileName, f.errorString());
        return false;
    }
    QXmlStreamReader r(&f);
    QList<Message> found; // added once the whole form has been read: a form with an error gives nothing
    QString context;
    bool haveContext = false;
    bool inList = false;
    QXmlStreamAttributes listAttributes;
    int listLine = 0;
    while (!r.atEnd()) {
        r.readNext();
        if (r.isEndElement() && r.name() == QLatin1String("stringlist")) {
            inList = false;
            continue;
        }
        if (!r.isStartElement())
            continue;
        if (r.name() == QLatin1String("class")) {
            const QString name = r.readElementText();
            if (!haveContext)
                context = name;
            haveContext = true;
        } else if (r.name() == QLatin1String("stringlist")) {
            inList = true;
            listAttributes = r.attributes();
            listLine = static_cast<int>(r.lineNumber());
        } else if (r.name() == QLatin1String("string")) {
            const QXmlStreamAttributes attributes = inList ? listAttributes : r.attributes();
            const int line = inList ? listLine : static_cast<int>(r.lineNumber());
            const QString text = r.readElementText(QXmlStreamReader::IncludeChildElements);
            if (!haveContext || attributes.value(QLatin1String("notr")) == QLatin1String("true") ||
                text.trimmed().isEmpty())
                continue;
            Message m;
            m.sourceText = text;
            m.comment = attributes.value(QLatin1String("comment")).toString();
            m.extraComment = attributes.value(QLatin1String("extracomment")).toString();
            m.id = attributes.value(QLatin1String("id")).toString();
            if (m.id.isEmpty())
                m.context = context;
            m.type = Message::Type::Unfinished;
            m.locations.append({fileName, line});
            m.translations.append(QString());
            found.append(std::move(m));
        }
    }
    if (r.hasError()) {
        if (error)
            *error = QStringLiteral("XML error: Parse error at line %1, column %2 (%3).\nParse error in UI file")
                         .arg(r.lineNumber())
                         .arg(r.columnNumber())
                         .arg(r.errorString());
        return false;
    }
    extraction->startFile();
    for (Message &m : found)
        extraction->add(std::move(m));
    return true;
}

} // namespace NtLinguist
