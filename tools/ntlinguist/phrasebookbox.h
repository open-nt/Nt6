// MIT License - see LICENSE
//
// The Edit Phrase Book window, laid out as Qt Linguist's: the source phrase, translation and definition of the current
// phrase above the list of all of them, sorted by source phrase, and New Entry, Remove Entry, Settings, Save and
// Close beside them. Changes go into the book at once; Save writes it.
#pragma once

#include <QtWidgets/qdialog.h>

class QLineEdit;
class QPushButton;
class QSortFilterProxyModel;
class QStandardItemModel;
class QTreeView;

namespace NtLinguistApp {

class PhraseBook;

class PhraseBookBox : public QDialog {
    Q_OBJECT
public:
    explicit PhraseBookBox(PhraseBook *book, QWidget *parent = nullptr);

    QTreeView *phraseList() const { return m_list; }
    // Adds a phrase "(New Entry)" and makes it the current one, its source phrase selected for typing over.
    void newPhrase();
    // Removes the current phrase.
    void removePhrase();
    // Writes the book; reports an error. Returns true if it was written.
    bool save();
    // Asks for the book's languages.
    void settings();

private:
    void fill();
    void currentChanged();
    void fieldEdited();
    void updateTitle();
    int currentPhrase() const;

    PhraseBook *m_book;
    QLineEdit *m_source;
    QLineEdit *m_target;
    QLineEdit *m_definition;
    QTreeView *m_list;
    QStandardItemModel *m_model;
    QSortFilterProxyModel *m_proxy;
    QPushButton *m_remove;
    bool m_filling = false;
};

} // namespace NtLinguistApp
