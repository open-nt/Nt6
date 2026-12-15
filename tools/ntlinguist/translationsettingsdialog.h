// MIT License - see LICENSE
//
// The settings of a translation file or a phrase book, as Qt Linguist asks for them: the source and the target
// language, each a language and a country or region.
#pragma once

#include <QtWidgets/qdialog.h>

class QComboBox;

namespace NtLinguistApp {

class TranslationSettingsDialog : public QDialog {
    Q_OBJECT
public:
    explicit TranslationSettingsDialog(QWidget *parent = nullptr);

    // Shows the settings of the file `name` ("app_de"): its languages as locale names ("de_DE", empty for none).
    void setSettings(const QString &name, const QString &language, const QString &sourceLanguage);
    // The languages chosen, as locale names: "de_AT", "de" for any territory, empty for POSIX.
    QString language() const;
    QString sourceLanguage() const;

private:
    struct Side {
        QComboBox *language = nullptr;
        QComboBox *territory = nullptr;
        // The locale name shown first, given back as it is while neither choice changes ("sr_Latn_RS").
        QString original;
        int originalLanguage = -1;
        int originalTerritory = -1;
    };
    void createSide(Side *side, const char *title, const char *prefix);
    static void select(Side *side, const QString &locale);
    static void fillTerritories(Side *side, const QString &territory);
    static QString locale(const Side &side);

    Side m_source;
    Side m_target;
};

} // namespace NtLinguistApp
