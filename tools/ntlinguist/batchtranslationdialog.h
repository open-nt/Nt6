// MIT License - see LICENSE
//
// The Batch Translation dialog of ntlinguist, laid out as Qt Linguist's: what to translate, and the open phrase books
// in the order they are tried, each of them on or off.
#pragma once

#include <QtWidgets/qdialog.h>

class QCheckBox;
class QListView;
class QStandardItemModel;

namespace NtLinguistApp {

class PhraseBook;

class BatchTranslationDialog : public QDialog {
    Q_OBJECT
public:
    explicit BatchTranslationDialog(QWidget *parent = nullptr);

    // Lists `books`, all of them on, in this order.
    void setPhraseBooks(const QList<PhraseBook *> &books);
    // The books that are on, in the order of the list.
    QList<PhraseBook *> phraseBooks() const;
    QListView *phraseBookList() const { return m_list; }
    // Moves the current book up or down the list.
    void moveCurrent(int by);

    bool markFinished() const;
    bool retranslate() const;
    bool translateFinished() const;

signals:
    void run();

private:
    QCheckBox *m_markFinished;
    QCheckBox *m_retranslate;
    QCheckBox *m_translateFinished;
    QListView *m_list;
    QStandardItemModel *m_model;
    QList<PhraseBook *> m_books; // by the index each item holds
};

} // namespace NtLinguistApp
