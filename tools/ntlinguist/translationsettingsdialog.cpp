// MIT License - see LICENSE
#include "translationsettingsdialog.h"

#include "translator.h"

#include <QtCore/qlocale.h>
#include <QtCore/qset.h>
#include <QtWidgets/qboxlayout.h>
#include <QtWidgets/qcombobox.h>
#include <QtWidgets/qdialogbuttonbox.h>
#include <QtWidgets/qgridlayout.h>
#include <QtWidgets/qgroupbox.h>
#include <QtWidgets/qlabel.h>

#include <algorithm>
#include <utility>

namespace NtLinguistApp {

namespace {

// The language part and the territory part of a locale name ("sr_Latn_RS" gives "sr" and "RS").
std::pair<QString, QString> splitLocale(const QString &name) {
    const QStringList parts = name.split(QLatin1Char('_'));
    QString territory;
    for (qsizetype i = 1; i < parts.size(); ++i)
        if (parts.at(i).size() != 4) // not a script
            territory = parts.at(i);
    return {parts.constFirst(), territory};
}

// "German (Deutsch)": the language in English and, where Nt knows it, in itself.
QString languageText(QLocale::Language language) {
    QString text = QLocale::languageToString(language);
    const QString native = QLocale(language).nativeLanguageName();
    if (language != QLocale::English && !native.isEmpty())
        text += QStringLiteral(" (") + native + QLatin1Char(')');
    return text;
}

} // namespace

TranslationSettingsDialog::TranslationSettingsDialog(QWidget *parent) : QDialog(parent) {
    setObjectName(QStringLiteral("TranslationSettingsDialog"));
    auto *layout = new QVBoxLayout(this);
    createSide(&m_source, "Source language", "src");
    createSide(&m_target, "Target language", "tgt");
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    buttons->setObjectName(QStringLiteral("buttonBox"));
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(m_source.language->parentWidget());
    layout->addWidget(m_target.language->parentWidget());
    layout->addWidget(buttons);
}

void TranslationSettingsDialog::createSide(Side *side, const char *title, const char *prefix) {
    const QString p = QString::fromLatin1(prefix);
    auto *box = new QGroupBox(QString::fromLatin1(title), this);
    box->setObjectName(p + QStringLiteral("GroupBox"));
    auto *grid = new QGridLayout(box);
    auto *languageLabel = new QLabel(QStringLiteral("Language"), box);
    languageLabel->setObjectName(p + QStringLiteral("LblLanguage"));
    auto *territoryLabel = new QLabel(QStringLiteral("Country/Region"), box);
    territoryLabel->setObjectName(p + QStringLiteral("LblCountry"));
    side->language = new QComboBox(box);
    side->language->setObjectName(p + QStringLiteral("CbLanguageList"));
    side->territory = new QComboBox(box);
    side->territory->setObjectName(p + QStringLiteral("CbCountryList"));
    grid->addWidget(languageLabel, 0, 0);
    grid->addWidget(side->language, 0, 1);
    grid->addWidget(territoryLabel, 1, 0);
    grid->addWidget(side->territory, 1, 1);
    grid->setColumnStretch(1, 1);

    // POSIX first, then the languages by name.
    QList<std::pair<QString, QString>> languages;
    for (int l = QLocale::C + 1; l <= QLocale::LastLanguage; ++l) {
        const auto language = QLocale::Language(l);
        languages.append({languageText(language), QLocale::languageToCode(language)});
    }
    std::sort(languages.begin(), languages.end(), [](const auto &a, const auto &b) {
        return QString::localeAwareCompare(a.first, b.first) < 0;
    });
    side->language->addItem(QStringLiteral("POSIX"), QString());
    for (const auto &[text, code] : std::as_const(languages))
        side->language->addItem(text, code);
    connect(side->language, &QComboBox::currentIndexChanged, this, [side] { fillTerritories(side, QString()); });
}

void TranslationSettingsDialog::fillTerritories(Side *side, const QString &territory) {
    const QSignalBlocker blocker(side->territory);
    side->territory->clear();
    side->territory->addItem(QStringLiteral("Any Territory"), QString());
    const QString code = side->language->currentData().toString();
    const QLocale::Language language = QLocale::codeToLanguage(code);
    if (!code.isEmpty() && language != QLocale::AnyLanguage) {
        QList<std::pair<QString, QString>> territories;
        QSet<QLocale::Territory> seen;
        for (const QLocale &l : QLocale::matchingLocales(language, QLocale::AnyScript, QLocale::AnyTerritory)) {
            if (l.territory() == QLocale::AnyTerritory || seen.contains(l.territory()))
                continue;
            seen.insert(l.territory());
            QString text = QLocale::territoryToString(l.territory());
            if (const QString native = l.nativeTerritoryName(); !native.isEmpty())
                text += QStringLiteral(" (") + native + QLatin1Char(')');
            territories.append({text, QLocale::territoryToCode(l.territory())});
        }
        std::sort(territories.begin(), territories.end(), [](const auto &a, const auto &b) {
            return QString::localeAwareCompare(a.first, b.first) < 0;
        });
        for (const auto &[text, c] : std::as_const(territories))
            side->territory->addItem(text, c);
    }
    if (territory.isEmpty())
        return;
    int i = side->territory->findData(territory);
    if (i < 0) {
        // A territory Nt does not know for the language is kept as it is.
        side->territory->addItem(territory, territory);
        i = side->territory->count() - 1;
    }
    side->territory->setCurrentIndex(i);
}

void TranslationSettingsDialog::select(Side *side, const QString &locale) {
    // As Qt Linguist, "de" is the language lupdate makes of it, "de_DE".
    QString name = NtLinguist::localeName(locale);
    if (name.isEmpty())
        name = locale;
    const auto [language, territory] = splitLocale(name);
    int i = side->language->findData(language);
    if (i < 0) {
        // A language Nt does not know is kept as its code.
        side->language->addItem(language, language);
        i = side->language->count() - 1;
    }
    {
        const QSignalBlocker blocker(side->language);
        side->language->setCurrentIndex(i);
    }
    fillTerritories(side, territory);
    side->original = locale;
    side->originalLanguage = side->language->currentIndex();
    side->originalTerritory = side->territory->currentIndex();
}

void TranslationSettingsDialog::setSettings(const QString &name, const QString &language,
                                            const QString &sourceLanguage) {
    setWindowTitle(QStringLiteral("Settings for '%1' - Nt Linguist").arg(name));
    select(&m_source, sourceLanguage);
    select(&m_target, language);
}

QString TranslationSettingsDialog::locale(const Side &side) {
    if (side.language->currentIndex() == side.originalLanguage &&
        side.territory->currentIndex() == side.originalTerritory)
        return side.original;
    const QString language = side.language->currentData().toString();
    const QString territory = side.territory->currentData().toString();
    if (language.isEmpty())
        return QString();
    return territory.isEmpty() ? language : language + QLatin1Char('_') + territory;
}

QString TranslationSettingsDialog::language() const { return locale(m_target); }

QString TranslationSettingsDialog::sourceLanguage() const { return locale(m_source); }

} // namespace NtLinguistApp
