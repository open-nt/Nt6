// MIT License - see LICENSE
#pragma once

// The locale of a form: <locale language="English" country="UnitedStates"/> names a QLocale by the names of the
// languages and territories of the enumerations, which this derives from their readable names (the letters and digits
// of the name, so "United States" is "UnitedStates").

#include <QtCore/qlocale.h>
#include <QtCore/qstring.h>
#include <QtCore/qstringlist.h>

namespace QtUiPrivate {

inline QString localeIdentifier(const QString &readable) {
    QString id;
    for (QChar c : readable)
        if (c.unicode() < 128 && c.isLetterOrNumber())
            id += c;
    return id;
}

inline QString localeLanguageName(QLocale::Language language) {
    return localeIdentifier(QLocale::languageToString(language));
}

inline QString localeTerritoryName(QLocale::Territory territory) {
    return territory == QLocale::AnyTerritory ? QStringLiteral("AnyTerritory")
                                              : localeIdentifier(QLocale::territoryToString(territory));
}

// Every language and territory that has a name, in the order of the enumerations.
inline QList<QLocale::Language> localeLanguages() {
    QList<QLocale::Language> list;
    for (int i = QLocale::AnyLanguage; i <= QLocale::LastLanguage; ++i)
        if (!localeLanguageName(static_cast<QLocale::Language>(i)).isEmpty())
            list << static_cast<QLocale::Language>(i);
    return list;
}

inline QList<QLocale::Territory> localeTerritories() {
    QList<QLocale::Territory> list;
    for (int i = QLocale::AnyTerritory; i <= QLocale::LastTerritory; ++i)
        if (!localeTerritoryName(static_cast<QLocale::Territory>(i)).isEmpty())
            list << static_cast<QLocale::Territory>(i);
    return list;
}

inline QLocale::Language localeLanguage(const QString &name) {
    for (QLocale::Language l : localeLanguages())
        if (localeLanguageName(l) == name)
            return l;
    return QLocale::C;
}

inline QLocale::Territory localeTerritory(const QString &name) {
    for (QLocale::Territory t : localeTerritories())
        if (localeTerritoryName(t) == name)
            return t;
    return QLocale::AnyTerritory;
}

} // namespace QtUiPrivate
