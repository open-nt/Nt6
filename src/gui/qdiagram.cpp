// MIT License - see LICENSE
#include "qdiagram_p.h"

#include <QtCore/qbytearray.h>
#include <QtCore/qurl.h>

namespace {

struct Scheme {
    QtPrivate::DiagramLanguage language;
    const char *scheme;
    const char *fence;
};

constexpr Scheme Schemes[] = {
    {QtPrivate::DiagramLanguage::Mermaid, "mermaid", "mermaid"},     {QtPrivate::DiagramLanguage::Dot, "dot", "dot"},
    {QtPrivate::DiagramLanguage::Svgbob, "svgbob", "bob"},           {QtPrivate::DiagramLanguage::Math, "math", "math"},
    {QtPrivate::DiagramLanguage::InlineMath, "math-inline", "math"},
};

const Scheme &schemeOf(QtPrivate::DiagramLanguage language) {
    for (const Scheme &s : Schemes) {
        if (s.language == language)
            return s;
    }
    return Schemes[0];
}

} // namespace

bool QtPrivate::diagramLanguage(const QString &word, DiagramLanguage *language) {
    const QString w = word.toLower();
    if (w == QStringLiteral("mermaid"))
        *language = DiagramLanguage::Mermaid;
    else if (w == QStringLiteral("dot") || w == QStringLiteral("graphviz"))
        *language = DiagramLanguage::Dot;
    else if (w == QStringLiteral("bob") || w == QStringLiteral("svgbob"))
        *language = DiagramLanguage::Svgbob;
    else if (w == QStringLiteral("math"))
        *language = DiagramLanguage::Math;
    else
        return false;
    return true;
}

QString QtPrivate::diagramFence(DiagramLanguage language) { return QString::fromLatin1(schemeOf(language).fence); }

bool QtPrivate::diagramCheck(DiagramLanguage language, const QString &source, QString *error) {
    switch (language) {
    case DiagramLanguage::Mermaid:
        return mermaidCheck(source, error);
    case DiagramLanguage::Dot:
        return dotCheck(source, error);
    case DiagramLanguage::Svgbob:
        return svgbobCheck(source, error);
    case DiagramLanguage::Math:
    case DiagramLanguage::InlineMath:
        return mathCheck(source, error);
    }
    return false;
}

QImage QtPrivate::diagramImage(DiagramLanguage language, const QString &source, const QFont &font,
                               const MermaidTheme &theme, qreal ratio, QString *error) {
    switch (language) {
    case DiagramLanguage::Mermaid:
        return mermaidImage(source, font, theme, ratio, error);
    case DiagramLanguage::Dot:
        return dotImage(source, font, theme, ratio, error);
    case DiagramLanguage::Svgbob:
        return svgbobImage(source, font, theme, ratio, error);
    case DiagramLanguage::Math:
        return mathImage(source, font, theme.text, ratio, true, error);
    case DiagramLanguage::InlineMath:
        return mathImage(source, font, theme.text, ratio, false, error);
    }
    return QImage();
}

QString QtPrivate::diagramUrl(DiagramLanguage language, const QString &source) {
    return QString::fromLatin1(schemeOf(language).scheme) + QChar(':') +
           QString::fromLatin1(
               source.toUtf8().toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals));
}

bool QtPrivate::diagramSource(const QUrl &url, DiagramLanguage *language, QString *source) {
    const QString scheme = url.scheme();
    for (const Scheme &s : Schemes) {
        if (scheme != QString::fromLatin1(s.scheme))
            continue;
        *language = s.language;
        *source = QString::fromUtf8(QByteArray::fromBase64(url.path().toLatin1(), QByteArray::Base64UrlEncoding));
        return true;
    }
    return false;
}
