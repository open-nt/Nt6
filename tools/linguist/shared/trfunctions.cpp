// MIT License - see LICENSE
//
// The spellings of the translation functions, as lupdate's -tr-function-alias sets them.

#include "translator.h"

#include <array>

namespace NtLinguist {

namespace {

constexpr std::array<const char *, 20> kNames = {
    "Q_DECLARE_TR_FUNCTIONS", "QT_TR_N_NOOP",      "QT_TRID_N_NOOP",          "QT_TRANSLATE_N_NOOP",
    "QT_TRANSLATE_N_NOOP3",   "QT_TR_NOOP",        "QT_TRID_NOOP",            "QT_TRANSLATE_NOOP",
    "QT_TRANSLATE_NOOP3",     "QT_TR_NOOP_UTF8",   "QT_TRANSLATE_NOOP_UTF8",  "QT_TRANSLATE_NOOP3_UTF8",
    "findMessage",            "qtTrId",            "tr",                      "trUtf8",
    "translate",              "qsTr",              "qsTrId",                  "qsTranslate",
};

} // namespace

TrFunctions::TrFunctions() {
    for (const char *name : kNames)
        spellings.append(QStringList{QString::fromLatin1(name)});
    index();
}

void TrFunctions::index() {
    // Later functions take a name over from earlier ones, as in lupdate.
    functions.clear();
    for (qsizetype i = 0; i < spellings.size(); ++i)
        for (const QString &name : std::as_const(spellings.at(i)))
            functions.insert(name, static_cast<TrFunction>(i));
}

bool TrFunctions::alias(const QString &mappings, QString *error) {
    bool ok = true;
    for (const QString &mapping : mappings.split(QLatin1Char(','), Qt::SkipEmptyParts)) {
        const qsizetype equals = mapping.indexOf(QLatin1Char('='));
        if (equals < 0) {
            *error = QStringLiteral("tr-function mapping '%1' in -tr-function-alias is missing the '='.\n").arg(mapping);
            ok = false;
            break;
        }
        QString name = mapping.left(equals);
        const bool add = name.endsWith(QLatin1Char('+'));
        if (add)
            name.chop(1);
        qsizetype f = 0;
        while (f < spellings.size() && name != QLatin1String(kNames.at(static_cast<std::size_t>(f))))
            ++f;
        if (f == spellings.size()) {
            QStringList all;
            for (const char *n : kNames)
                all.append(QString::fromLatin1(n));
            *error = QStringLiteral("Unknown tr-function '%1' in -tr-function-alias option.\nAvailable tr-functions are: %2")
                         .arg(name, all.join(QLatin1Char(',')));
            ok = false;
            break;
        }
        const QString spelling = mapping.mid(equals + 1);
        if (spelling.isEmpty()) {
            *error = QStringLiteral("Empty alias for tr-function '%1' in -tr-function-alias option.\n").arg(name);
            ok = false;
            break;
        }
        if (add)
            spellings[f].append(spelling);
        else
            spellings[f] = QStringList{spelling};
    }
    index();
    return ok;
}

TrFunction TrFunctions::function(const QString &name) const { return functions.value(name, TrFunction::None); }

TrFunction TrFunctions::function(const QByteArray &name) const { return function(QString::fromUtf8(name)); }

QString TrFunctions::help() const {
    QString text;
    for (qsizetype i = 0; i < spellings.size(); ++i)
        text += QStringLiteral("             %1 (=%2)\n")
                    .arg(QLatin1String(kNames.at(static_cast<std::size_t>(i))), spellings.at(i).join(QLatin1Char('=')));
    return text;
}

} // namespace NtLinguist
