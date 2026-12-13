// MIT License - see LICENSE
//
// The Find and the Search And Translate dialogs of ntlinguist, laid out as Qt Linguist's. Neither is modal; the main
// window does the searching when they ask.
#pragma once

#include <QtWidgets/qdialog.h>

class QCheckBox;
class QComboBox;
class QLineEdit;
class QPushButton;

namespace NtLinguistApp {

struct FindOptions {
    enum Status { All, Finished, Unfinished };
    QString text;
    bool comments = true;
    bool sourceTexts = true;
    bool translations = true;
    bool matchCase = false;
    bool regularExpression = false;
    bool ignoreAccelerators = true;
    bool skipObsolete = false;
    Status status = All;

    // Whether `haystack` holds what is looked for.
    bool matches(const QString &haystack) const;
};

class FindDialog : public QDialog {
    Q_OBJECT
public:
    explicit FindDialog(QWidget *parent = nullptr);

    FindOptions options() const;
    QLineEdit *findWhat() const { return m_text; }
    // Selects the text to look for and shows the dialog.
    void find();

signals:
    void findNext();

private:
    QLineEdit *m_text;
    QPushButton *m_findNext;
    QCheckBox *m_comments;
    QCheckBox *m_sourceTexts;
    QCheckBox *m_translations;
    QCheckBox *m_matchCase;
    QCheckBox *m_regularExpression;
    QCheckBox *m_ignoreAccelerators;
    QCheckBox *m_skipObsolete;
    QComboBox *m_status;
};

class TranslateDialog : public QDialog {
    Q_OBJECT
public:
    explicit TranslateDialog(QWidget *parent = nullptr);

    QString findText() const;
    QString translation() const;
    bool matchCase() const;
    bool markFinished() const;
    QLineEdit *findWhat() const { return m_find; }
    QLineEdit *translateTo() const { return m_translateTo; }

signals:
    void findNext();
    void translate();
    void translateAll();

private:
    void updateButtons();

    QLineEdit *m_find;
    QLineEdit *m_translateTo;
    QCheckBox *m_matchCase;
    QCheckBox *m_markFinished;
    QPushButton *m_findNext;
    QPushButton *m_translate;
    QPushButton *m_translateAll;
};

} // namespace NtLinguistApp
