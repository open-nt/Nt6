// MIT License - see LICENSE
#include "batchtranslationdialog.h"

#include "phrasebook.h"

#include <QtGui/qstandarditemmodel.h>
#include <QtWidgets/qboxlayout.h>
#include <QtWidgets/qcheckbox.h>
#include <QtWidgets/qgroupbox.h>
#include <QtWidgets/qlabel.h>
#include <QtWidgets/qlistview.h>
#include <QtWidgets/qpushbutton.h>

namespace NtLinguistApp {

namespace {

constexpr int kBookRole = Qt::UserRole + 1;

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

BatchTranslationDialog::BatchTranslationDialog(QWidget *parent) : QDialog(parent) {
    setObjectName(QStringLiteral("BatchTranslationDialog"));
    auto *options = new QGroupBox(QStringLiteral("Options"), this);
    options->setObjectName(QStringLiteral("groupBox"));
    m_markFinished = checkBox(options, "ckMarkFinished", "Set translated entries to finished", true);
    m_retranslate = checkBox(options, "ckTranslateTranslated", "Retranslate entries with existing translation", false);
    m_translateFinished = checkBox(options, "ckTranslateFinished", "Translate also finished entries", false);
    m_translateFinished->setToolTip(QStringLiteral("Note that the modified entries will be reset to unfinished if 'Set "
                                                   "translated entries to finished' above is unchecked"));
    auto *optionsLayout = new QVBoxLayout(options);
    for (QCheckBox *c : {m_markFinished, m_retranslate, m_translateFinished})
        optionsLayout->addWidget(c);

    auto *books = new QGroupBox(QStringLiteral("Phrase book preference"), this);
    books->setObjectName(QStringLiteral("groupBox_2"));
    m_model = new QStandardItemModel(this);
    m_list = new QListView(books);
    m_list->setObjectName(QStringLiteral("phrasebookList"));
    m_list->setModel(m_model);
    m_list->setEditTriggers(QAbstractItemView::NoEditTriggers);
    QPushButton *up = button(books, "moveUpButton", "Move up");
    QPushButton *down = button(books, "moveDownButton", "Move down");
    auto *note = new QLabel(
        QStringLiteral("The batch translator will search through the selected phrase books in the order given above"),
        books);
    note->setObjectName(QStringLiteral("label"));
    note->setWordWrap(true);
    auto *booksLayout = new QVBoxLayout(books);
    auto *listRow = new QHBoxLayout;
    auto *moves = new QVBoxLayout;
    moves->addWidget(up);
    moves->addWidget(down);
    moves->addStretch(1);
    listRow->addWidget(m_list, 1);
    listRow->addLayout(moves);
    booksLayout->addLayout(listRow, 1);
    booksLayout->addWidget(note);

    QPushButton *runButton = button(this, "runButton", "&Run");
    runButton->setDefault(true);
    QPushButton *cancel = button(this, "cancelButton", "Cancel");
    auto *buttons = new QHBoxLayout;
    buttons->addStretch(1);
    buttons->addWidget(runButton);
    buttons->addWidget(cancel);
    auto *layout = new QVBoxLayout(this);
    layout->addWidget(options);
    layout->addWidget(books, 1);
    layout->addLayout(buttons);

    connect(up, &QPushButton::clicked, this, [this] { moveCurrent(-1); });
    connect(down, &QPushButton::clicked, this, [this] { moveCurrent(1); });
    connect(runButton, &QPushButton::clicked, this, &BatchTranslationDialog::run);
    connect(cancel, &QPushButton::clicked, this, &QDialog::reject);
    resize(437, 492);
}

void BatchTranslationDialog::setPhraseBooks(const QList<PhraseBook *> &books) {
    m_books = books;
    m_model->clear();
    for (qsizetype i = 0; i < books.size(); ++i) {
        auto *item = new QStandardItem(books.at(i)->friendlyName());
        item->setCheckable(true);
        item->setCheckState(Qt::Checked);
        item->setData(int(i), kBookRole);
        m_model->appendRow(item);
    }
}

QList<PhraseBook *> BatchTranslationDialog::phraseBooks() const {
    QList<PhraseBook *> out;
    for (int r = 0; r < m_model->rowCount(); ++r) {
        const QStandardItem *item = m_model->item(r);
        if (item->checkState() == Qt::Checked)
            out.append(m_books.value(item->data(kBookRole).toInt()));
    }
    return out;
}

void BatchTranslationDialog::moveCurrent(int by) {
    const int row = m_list->currentIndex().row();
    const int to = row + by;
    if (row < 0 || to < 0 || to >= m_model->rowCount())
        return;
    const QList<QStandardItem *> items = m_model->takeRow(row);
    m_model->insertRow(to, items);
    m_list->setCurrentIndex(m_model->index(to, 0));
}

bool BatchTranslationDialog::markFinished() const { return m_markFinished->isChecked(); }

bool BatchTranslationDialog::retranslate() const { return m_retranslate->isChecked(); }

bool BatchTranslationDialog::translateFinished() const { return m_translateFinished->isChecked(); }

} // namespace NtLinguistApp
