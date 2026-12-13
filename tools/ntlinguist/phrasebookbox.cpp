// MIT License - see LICENSE
#include "phrasebookbox.h"

#include "phrasebook.h"
#include "translationsettingsdialog.h"

#include <QtCore/qfileinfo.h>
#include <QtCore/qsortfilterproxymodel.h>
#include <QtGui/qstandarditemmodel.h>
#include <QtWidgets/qboxlayout.h>
#include <QtWidgets/qgridlayout.h>
#include <QtWidgets/qheaderview.h>
#include <QtWidgets/qlabel.h>
#include <QtWidgets/qlineedit.h>
#include <QtWidgets/qmessagebox.h>
#include <QtWidgets/qpushbutton.h>
#include <QtWidgets/qtreeview.h>

#include <algorithm>

namespace NtLinguistApp {

namespace {

constexpr int kIndexRole = Qt::UserRole + 1;

} // namespace

PhraseBookBox::PhraseBookBox(PhraseBook *book, QWidget *parent) : QDialog(parent), m_book(book) {
    setObjectName(QStringLiteral("PhraseBookBox"));
    const auto label = [this](const char *name, const char *text, QLineEdit *buddy) {
        auto *l = new QLabel(QString::fromUtf8(text), this);
        l->setObjectName(QString::fromLatin1(name));
        l->setBuddy(buddy);
        return l;
    };
    const auto edit = [this](const char *name) {
        auto *e = new QLineEdit(this);
        e->setObjectName(QString::fromLatin1(name));
        connect(e, &QLineEdit::textEdited, this, &PhraseBookBox::fieldEdited);
        return e;
    };
    const auto button = [this](const char *name, const char *text) {
        auto *b = new QPushButton(QString::fromUtf8(text), this);
        b->setObjectName(QString::fromLatin1(name));
        b->setAutoDefault(false);
        return b;
    };
    m_source = edit("sourceLed");
    m_target = edit("targetLed");
    m_definition = edit("definitionLed");
    m_model = new QStandardItemModel(0, 3, this);
    m_model->setHorizontalHeaderLabels(
        {QStringLiteral("Source phrase"), QStringLiteral("Translation"), QStringLiteral("Definition")});
    m_proxy = new QSortFilterProxyModel(this);
    m_proxy->setSortCaseSensitivity(Qt::CaseInsensitive);
    m_proxy->setSourceModel(m_model);
    m_list = new QTreeView(this);
    m_list->setObjectName(QStringLiteral("phraseList"));
    m_list->setRootIsDecorated(false);
    m_list->setUniformRowHeights(true);
    m_list->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_list->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_list->setSelectionMode(QAbstractItemView::SingleSelection);
    m_list->setModel(m_proxy);
    m_list->setSortingEnabled(true);
    m_list->sortByColumn(0, Qt::AscendingOrder);
    QPushButton *newButton = button("newBut", "&New Entry");
    m_remove = button("removeBut", "&Remove Entry");
    QPushButton *settingsButton = button("settingsBut", "Settin&gs...");
    QPushButton *saveButton = button("saveBut", "&Save");
    QPushButton *closeButton = button("closeBut", "Close");

    auto *grid = new QGridLayout(this);
    grid->addWidget(label("source", "S&ource phrase:", m_source), 0, 0);
    grid->addWidget(m_source, 0, 1);
    grid->addWidget(newButton, 0, 2);
    grid->addWidget(label("target", "&Translation:", m_target), 1, 0);
    grid->addWidget(m_target, 1, 1);
    grid->addWidget(m_remove, 1, 2);
    grid->addWidget(label("definition", "&Definition:", m_definition), 2, 0);
    grid->addWidget(m_definition, 2, 1);
    grid->addWidget(settingsButton, 2, 2);
    grid->addWidget(m_list, 3, 0, 1, 2);
    auto *side = new QVBoxLayout;
    side->addWidget(saveButton);
    side->addWidget(closeButton);
    side->addStretch(1);
    grid->addLayout(side, 3, 2);
    grid->setRowStretch(3, 1);
    grid->setColumnStretch(1, 1);
    m_list->header()->resizeSection(0, 150);
    m_list->header()->resizeSection(1, 150);

    connect(newButton, &QPushButton::clicked, this, &PhraseBookBox::newPhrase);
    connect(m_remove, &QPushButton::clicked, this, &PhraseBookBox::removePhrase);
    connect(settingsButton, &QPushButton::clicked, this, &PhraseBookBox::settings);
    connect(saveButton, &QPushButton::clicked, this, &PhraseBookBox::save);
    connect(closeButton, &QPushButton::clicked, this, &QDialog::accept);
    connect(m_list->selectionModel(), &QItemSelectionModel::currentChanged, this, &PhraseBookBox::currentChanged);
    connect(m_book, &PhraseBook::modifiedChanged, this, &PhraseBookBox::updateTitle);

    fill();
    currentChanged();
    updateTitle();
    resize(600, 450);
}

void PhraseBookBox::fill() {
    m_filling = true;
    m_model->removeRows(0, m_model->rowCount());
    const QList<Phrase> &phrases = m_book->phrases();
    for (qsizetype i = 0; i < phrases.size(); ++i) {
        QList<QStandardItem *> row;
        for (const QString &text : {phrases.at(i).source, phrases.at(i).target, phrases.at(i).definition}) {
            auto *item = new QStandardItem(text);
            item->setData(int(i), kIndexRole);
            row.append(item);
        }
        m_model->appendRow(row);
    }
    m_filling = false;
}

int PhraseBookBox::currentPhrase() const {
    const QModelIndex i = m_list->currentIndex();
    return i.isValid() ? i.data(kIndexRole).toInt() : -1;
}

void PhraseBookBox::currentChanged() {
    if (m_filling)
        return;
    const int i = currentPhrase();
    const bool has = i >= 0 && i < m_book->phrases().size();
    const Phrase p = has ? m_book->phrases().at(i) : Phrase();
    m_source->setText(p.source);
    m_target->setText(p.target);
    m_definition->setText(p.definition);
    for (QWidget *w : {static_cast<QWidget *>(m_source), static_cast<QWidget *>(m_target),
                       static_cast<QWidget *>(m_definition), static_cast<QWidget *>(m_remove)})
        w->setEnabled(has);
}

void PhraseBookBox::fieldEdited() {
    const int i = currentPhrase();
    if (i < 0)
        return;
    const Phrase p{m_source->text(), m_target->text(), m_definition->text()};
    m_book->setPhrase(i, p);
    const int row = m_proxy->mapToSource(m_list->currentIndex()).row();
    m_filling = true;
    m_model->item(row, 0)->setText(p.source);
    m_model->item(row, 1)->setText(p.target);
    m_model->item(row, 2)->setText(p.definition);
    m_filling = false;
}

void PhraseBookBox::newPhrase() {
    m_book->append({QStringLiteral("(New Entry)"), QString(), QString()});
    fill();
    const qsizetype added = m_book->phrases().size() - 1;
    for (int r = 0; r < m_model->rowCount(); ++r) {
        if (m_model->item(r, 0)->data(kIndexRole).toInt() == added) {
            m_list->setCurrentIndex(m_proxy->mapFromSource(m_model->index(r, 0)));
            break;
        }
    }
    currentChanged();
    m_source->setFocus();
    m_source->selectAll();
}

void PhraseBookBox::removePhrase() {
    const int i = currentPhrase();
    if (i < 0)
        return;
    const int row = m_list->currentIndex().row();
    m_book->remove(i);
    fill();
    if (m_proxy->rowCount())
        m_list->setCurrentIndex(m_proxy->index(std::min(row, m_proxy->rowCount() - 1), 0));
    currentChanged();
}

bool PhraseBookBox::save() {
    QString error;
    if (!m_book->save(QString(), &error)) {
        QMessageBox::warning(this, QStringLiteral("Nt Linguist"), error);
        return false;
    }
    return true;
}

void PhraseBookBox::settings() {
    TranslationSettingsDialog dialog(this);
    dialog.setSettings(QFileInfo(m_book->fileName()).completeBaseName(), m_book->language(), m_book->sourceLanguage());
    if (dialog.exec() == QDialog::Accepted)
        m_book->setLanguages(dialog.language(), dialog.sourceLanguage());
}

void PhraseBookBox::updateTitle() {
    setWindowTitle(m_book->friendlyName() + QStringLiteral("[*] - Nt Linguist"));
    setWindowModified(m_book->isModified());
}

} // namespace NtLinguistApp
