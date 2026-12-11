// MIT License - see LICENSE
//
// Locale names, as lupdate and lconvert turn them into the language of a file.

#include "translator.h"

#include <QtCore/qfileinfo.h>
#include <QtCore/qregularexpression.h>

#include <algorithm>
#include <cstring>
#include <iterator>

namespace NtLinguist {

namespace {

struct LocaleName {
    const char *name;
    const char *language;
};

const LocaleName kLocaleNames[] = {
#include "locales.inc"
};

} // namespace

QString localeName(const QString &name) {
    QString n = name;
    const qsizetype cut = n.indexOf(QRegularExpression(QStringLiteral("[.@]")));
    if (cut >= 0)
        n.truncate(cut);
    const QStringList parts = n.split(QRegularExpression(QStringLiteral("[_-]")));
    const QString language = parts.constFirst().toLower();
    if (language.isEmpty())
        return QString();
    QString script;
    QString territory;
    for (qsizetype i = 1; i < parts.size() && i < 3; ++i) {
        const QString &p = parts.at(i);
        if (i == 1 && p.size() == 4)
            script = p.left(1).toUpper() + p.mid(1).toLower();
        else if (territory.isEmpty())
            territory = p.toUpper();
    }
    const auto find = [](const QString &key) {
        const QByteArray k = key.toLatin1();
        const auto end = std::end(kLocaleNames);
        const auto it =
            std::lower_bound(std::begin(kLocaleNames), end, k, [](const LocaleName &l, const QByteArray &b) {
                return std::strcmp(l.name, b.constData()) < 0;
            });
        return it != end && k == it->name ? QString::fromLatin1(it->language) : QString();
    };
    const QString underscore = QStringLiteral("_");
    for (const QString &key : {language + underscore + script + underscore + territory, language + underscore + script,
                               language + underscore + territory, language}) {
        if (key.contains(QLatin1String("__")) || key.endsWith(QLatin1Char('_')))
            continue;
        const QString found = find(key);
        if (!found.isEmpty())
            return found;
    }
    return QString();
}

QString languageFromFileName(const QString &fileName, bool wholeName) {
    const QString base = QFileInfo(fileName).completeBaseName();
    if (wholeName) {
        const QString language = localeName(base);
        if (!language.isEmpty())
            return language;
    }
    for (qsizetype i = 0; i < base.size(); ++i) {
        if (base.at(i) != QLatin1Char('_') && base.at(i) != QLatin1Char('.'))
            continue;
        const QString language = localeName(base.mid(i + 1));
        if (!language.isEmpty())
            return language;
    }
    return QString();
}

} // namespace NtLinguist
