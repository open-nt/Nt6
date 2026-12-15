// MIT License - see LICENSE
#include "finddialog.h"

#include <QtCore/qregularexpression.h>
#include <QtWidgets/qboxlayout.h>
#include <QtWidgets/qcheckbox.h>
#include <QtWidgets/qcombobox.h>
#include <QtWidgets/qgridlayout.h>
#include <QtWidgets/qgroupbox.h>
#include <QtWidgets/qlabel.h>
#include <QtWidgets/qlineedit.h>
#include <QtWidgets/qpushbutton.h>

namespace NtLinguistApp {

namespace {

// `text` without the '&' of its accelerators; "&&" stays a '&'.
QString withoutAccelerators(const QString &text) {
    QString out;
    out.reserve(text.size());
    for (qsizetype i = 0; i < text.size(); ++i) {
        if (text.at(i) == u'&') {
            if (i + 1 < text.size() && text.at(i + 1) == u'&')
                out += text.at(++i);
            continue;
        }
        out += text.at(i);
    }
    return out;
}

QCheckBox *checkBox(QWidget *parent, const char *name, const char *text, bool checked) {
    auto *c = new QCheckBox(QString::fromUtf8(text), parent);
    c->setObjectName(QString::fromLatin1(name));
    c->setChecked(checked);
    return c;
}

QPushButton *button(QWidget *parent, const char *name, const char *text) {
    auto *b = new QPushButton(QString::fromUtf8(text), parent);
    b->setObjectName(QString::fromLatin1(name));
    return b;
}

} // namespace

bool FindOptions::matches(const QString &haystack) const {
    if (text.isEmpty() || haystack.isEmpty())
        return false;
    const QString h = ignoreAccelerators ? withoutAccelerators(haystack) : haystack;
    if (regularExpression) {
        const QRegularExpression re(text, matchCase ? QRegularExpression::NoPatternOption
                                                    : QRegularExpression::CaseInsensitiveOption);
        return re.isValid() && re.match(h).hasMatch();
    }
    return h.contains(text, matchCase ? Qt::CaseSensitive : Qt::CaseInsensitive);
}

FindDialog::FindDialog(QWidget *parent) : QDialog(parent) {
    setObjectName(QStringLiteral("FindDialog"));
    setWindowTitle(QStringLiteral("Find"));
    m_text = new QLineEdit(this);
    m_text->setObjectName(QStringLiteral("led"));
    auto *label = new QLabel(QStringLiteral("&Find what:"), this);
    label->setObjectName(QStringLiteral("findWhat"));
    label->setBuddy(m_text);
    m_findNext = button(this, "findNxt", "Find Next");
    m_findNext->setDefault(true);
    m_findNext->setEnabled(false);
    QPushButton *cancel = button(this, "cancel", "Cancel");
    setWhatsThis(QStringLiteral("This window allows you to search for some text in the translation source file."));
    m_text->setWhatsThis(QStringLiteral("Type in the text to search for."));
    m_findNext->setWhatsThis(QStringLiteral("Click here to find the next occurrence of the text you typed in."));
    cancel->setWhatsThis(QStringLiteral("Click here to close this window."));

    auto *options = new QGroupBox(QStringLiteral("Options"), this);
    options->setObjectName(QStringLiteral("groupBox"));
    m_comments = checkBox(options, "comments", "&Comments", true);
    m_sourceTexts = checkBox(options, "sourceText", "&Source texts", true);
    m_translations = checkBox(options, "translations", "&Translations", true);
    m_matchCase = checkBox(options, "matchCase", "&Match case", false);
    m_regularExpression = checkBox(options, "useRegExp", "Regular &expression", false);
    m_ignoreAccelerators = checkBox(options, "ignoreAccelerators", "Ignore &accelerators", true);
    m_skipObsolete = checkBox(options, "skipObsolete", "Skip &obsolete", false);
    m_comments->setWhatsThis(QStringLiteral("Comments and contexts are searched when checked."));
    m_sourceTexts->setWhatsThis(QStringLiteral("Source texts are searched when checked."));
    m_translations->setWhatsThis(QStringLiteral("Translations are searched when checked."));
    m_matchCase->setWhatsThis(
        QStringLiteral("Texts such as 'TeX' and 'tex' are considered as different when checked."));
    m_regularExpression->setWhatsThis(QStringLiteral("Lets you use a Perl-compatible regular expression"));
    m_skipObsolete->setWhatsThis(QStringLiteral("Obsoleted messages are skipped when checked."));
    auto *statusLabel = new QLabel(QStringLiteral("T&ranslation status:"), options);
    statusLabel->setObjectName(QStringLiteral("labelState"));
    m_status = new QComboBox(options);
    m_status->setObjectName(QStringLiteral("statusFilter"));
    m_status->addItems({QStringLiteral("All"), QStringLiteral("Finished"), QStringLiteral("Unfinished")});
    m_status->setToolTip(QStringLiteral("Lets you filter the search target by translation status"));
    statusLabel->setBuddy(m_status);
    auto *grid = new QGridLayout(options);
    grid->addWidget(m_comments, 0, 0);
    grid->addWidget(m_matchCase, 0, 1);
    grid->addWidget(m_sourceTexts, 1, 0);
    grid->addWidget(m_regularExpression, 1, 1);
    grid->addWidget(m_translations, 2, 0);
    grid->addWidget(m_ignoreAccelerators, 2, 1);
    grid->addWidget(m_skipObsolete, 3, 1);
    grid->addWidget(statusLabel, 4, 0);
    grid->addWidget(m_status, 5, 0);
    grid->setRowStretch(6, 1);

    auto *layout = new QHBoxLayout(this);
    auto *left = new QVBoxLayout;
    auto *row = new QHBoxLayout;
    row->addWidget(label);
    row->addWidget(m_text, 1);
    left->addLayout(row);
    left->addWidget(options, 1);
    auto *buttons = new QVBoxLayout;
    buttons->addWidget(m_findNext);
    buttons->addWidget(cancel);
    buttons->addStretch(1);
    layout->addLayout(left, 1);
    layout->addLayout(buttons);

    connect(m_text, &QLineEdit::textChanged, this, [this](const QString &t) { m_findNext->setEnabled(!t.isEmpty()); });
    connect(m_findNext, &QPushButton::clicked, this, &FindDialog::findNext);
    connect(cancel, &QPushButton::clicked, this, &QDialog::reject);
}

FindOptions FindDialog::options() const {
    FindOptions o;
    o.text = m_text->text();
    o.comments = m_comments->isChecked();
    o.sourceTexts = m_sourceTexts->isChecked();
    o.translations = m_translations->isChecked();
    o.matchCase = m_matchCase->isChecked();
    o.regularExpression = m_regularExpression->isChecked();
    o.ignoreAccelerators = m_ignoreAccelerators->isChecked();
    o.skipObsolete = m_skipObsolete->isChecked();
    o.status = FindOptions::Status(m_status->currentIndex());
    return o;
}

void FindDialog::find() {
    m_text->setFocus();
    m_text->selectAll();
    show();
    raise();
    activateWindow();
}

TranslateDialog::TranslateDialog(QWidget *parent) : QDialog(parent) {
    setObjectName(QStringLiteral("TranslateDialog"));
    m_find = new QLineEdit(this);
    m_find->setObjectName(QStringLiteral("ledFindWhat"));
    m_translateTo = new QLineEdit(this);
    m_translateTo->setObjectName(QStringLiteral("ledTranslateTo"));
    auto *findLabel = new QLabel(QStringLiteral("Find &source text:"), this);
    findLabel->setObjectName(QStringLiteral("findWhat"));
    findLabel->setBuddy(m_find);
    auto *toLabel = new QLabel(QStringLiteral("&Translate to:"), this);
    toLabel->setObjectName(QStringLiteral("translateTo"));
    toLabel->setBuddy(m_translateTo);
    auto *options = new QGroupBox(QStringLiteral("Search options"), this);
    options->setObjectName(QStringLiteral("groupBox"));
    m_matchCase = checkBox(options, "ckMatchCase", "Match &case", false);
    m_matchCase->setWhatsThis(
        QStringLiteral("Texts such as 'TeX' and 'tex' are considered as different when checked."));
    setWhatsThis(QStringLiteral("This window allows you to search for some text in the translation source file."));
    m_find->setWhatsThis(QStringLiteral("Type in the text to search for."));
    m_translateTo->setWhatsThis(QStringLiteral("Type in the text to search for."));
    m_markFinished = checkBox(options, "ckMarkFinished", "Mark new translation as &finished", false);
    auto *box = new QVBoxLayout(options);
    box->addWidget(m_matchCase);
    box->addWidget(m_markFinished);
    m_findNext = button(this, "findNxt", "Find Next");
    m_findNext->setDefault(true);
    m_translate = button(this, "translate", "Translate");
    m_translateAll = button(this, "translateAll", "Translate All");
    QPushButton *cancel = button(this, "cancel", "Cancel");
    m_findNext->setWhatsThis(QStringLiteral("Click here to find the next occurrence of the text you typed in."));
    cancel->setWhatsThis(QStringLiteral("Click here to close this window."));

    auto *layout = new QHBoxLayout(this);
    auto *left = new QVBoxLayout;
    auto *fields = new QGridLayout;
    fields->addWidget(findLabel, 0, 0);
    fields->addWidget(m_find, 0, 1);
    fields->addWidget(toLabel, 1, 0);
    fields->addWidget(m_translateTo, 1, 1);
    fields->setColumnStretch(1, 1);
    left->addLayout(fields);
    left->addWidget(options, 1);
    auto *buttons = new QVBoxLayout;
    for (QPushButton *b : {m_findNext, m_translate, m_translateAll, cancel})
        buttons->addWidget(b);
    buttons->addStretch(1);
    layout->addLayout(left, 1);
    layout->addLayout(buttons);

    connect(m_find, &QLineEdit::textChanged, this, &TranslateDialog::updateButtons);
    connect(m_findNext, &QPushButton::clicked, this, &TranslateDialog::findNext);
    connect(m_translate, &QPushButton::clicked, this, &TranslateDialog::translate);
    connect(m_translateAll, &QPushButton::clicked, this, &TranslateDialog::translateAll);
    connect(cancel, &QPushButton::clicked, this, &QDialog::reject);
    updateButtons();
}

void TranslateDialog::updateButtons() {
    const bool text = !m_find->text().isEmpty();
    for (QPushButton *b : {m_findNext, m_translate, m_translateAll})
        b->setEnabled(text);
}

QString TranslateDialog::findText() const { return m_find->text(); }

QString TranslateDialog::translation() const { return m_translateTo->text(); }

bool TranslateDialog::matchCase() const { return m_matchCase->isChecked(); }

bool TranslateDialog::markFinished() const { return m_markFinished->isChecked(); }

} // namespace NtLinguistApp
