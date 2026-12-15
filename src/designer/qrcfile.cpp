// MIT License - see LICENSE
#include "qrcfile_p.h"

#include <QtCore/qfile.h>
#include <QtCore/qregularexpression.h>
#include <QtCore/qsavefile.h>

namespace QtDesignerPrivate {

namespace {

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
        default:
            out += c;
        }
    }
    return out;
}

QString unescape(QString s) {
    s.replace(QLatin1String("&lt;"), QLatin1String("<"));
    s.replace(QLatin1String("&gt;"), QLatin1String(">"));
    s.replace(QLatin1String("&quot;"), QLatin1String("\""));
    s.replace(QLatin1String("&apos;"), QLatin1String("'"));
    s.replace(QLatin1String("&amp;"), QLatin1String("&"));
    return s;
}

QString attributeOf(const QString &attributes, const QString &name) {
    const QRegularExpression re(QStringLiteral("\\b%1\\s*=\\s*(?:\"([^\"]*)\"|'([^']*)')").arg(name));
    const QRegularExpressionMatch m = re.match(attributes);
    return m.hasMatch() ? unescape(m.captured(1).isEmpty() ? m.captured(2) : m.captured(1)) : QString();
}

} // namespace

QString QrcEntry::resourcePath() const {
    QString p = prefix;
    if (!p.startsWith(QLatin1Char('/')))
        p.prepend(QLatin1Char('/'));
    if (!p.endsWith(QLatin1Char('/')))
        p.append(QLatin1Char('/'));
    return QLatin1Char(':') + p + (alias.isEmpty() ? file : alias);
}

bool QrcFile::fromText(const QString &text, QrcFile *result, QString *errorMessage) {
    if (!text.contains(QLatin1String("<RCC"))) {
        if (errorMessage)
            *errorMessage = QStringLiteral("not a resource collection (no RCC element)");
        return false;
    }
    result->entries.clear();
    const QRegularExpression tags(QStringLiteral("<qresource\\b([^>]*)>|</qresource>|<file\\b([^>]*)>([^<]*)</file>"));
    QString prefix = QStringLiteral("/");
    auto it = tags.globalMatch(text);
    while (it.hasNext()) {
        const QRegularExpressionMatch m = it.next();
        if (m.captured(0).startsWith(QLatin1String("<qresource"))) {
            prefix = attributeOf(m.captured(1), QStringLiteral("prefix"));
            if (prefix.isEmpty())
                prefix = QStringLiteral("/");
        } else if (m.captured(0).startsWith(QLatin1String("<file"))) {
            result->entries.append(
                {prefix, unescape(m.captured(3).trimmed()), attributeOf(m.captured(2), QStringLiteral("alias"))});
        }
    }
    return true;
}

bool QrcFile::load(const QString &path, QrcFile *result, QString *errorMessage) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        if (errorMessage)
            *errorMessage = f.errorString();
        return false;
    }
    return fromText(QString::fromUtf8(f.readAll()), result, errorMessage);
}

QString QrcFile::toText() const {
    QString out = QStringLiteral("<RCC>\n");
    QStringList prefixes;
    for (const QrcEntry &e : entries)
        if (!prefixes.contains(e.prefix))
            prefixes << e.prefix;
    for (const QString &p : std::as_const(prefixes)) {
        out += QStringLiteral("    <qresource prefix=\"%1\">\n").arg(escape(p));
        for (const QrcEntry &e : entries)
            if (e.prefix == p) {
                if (e.alias.isEmpty())
                    out += QStringLiteral("        <file>%1</file>\n").arg(escape(e.file));
                else
                    out +=
                        QStringLiteral("        <file alias=\"%1\">%2</file>\n").arg(escape(e.alias), escape(e.file));
            }
        out += QStringLiteral("    </qresource>\n");
    }
    return out + QStringLiteral("</RCC>\n");
}

bool QrcFile::save(const QString &path, QString *errorMessage) const {
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly) || f.write(toText().toUtf8()) < 0 || !f.commit()) {
        if (errorMessage)
            *errorMessage = f.errorString();
        return false;
    }
    return true;
}

} // namespace QtDesignerPrivate
