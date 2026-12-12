// MIT License - see LICENSE
//
// The editor of the current message, under the Strings view: its source text (and plural), the developer comments,
// then for each language a tinted block with the translation (one field per plural form) and the translator comment.
#pragma once

#include "datamodel.h"

#include <QtWidgets/qscrollarea.h>
#include <QtWidgets/qtextedit.h>

class QCheckBox;
class QLabel;
class QVBoxLayout;

namespace NtLinguistApp {

// A text field that is as high as its text.
class FormatTextEdit : public QTextEdit {
    Q_OBJECT
public:
    explicit FormatTextEdit(QWidget *parent = nullptr);
    // Sets the text without counting as an edit.
    void setText(const QString &text);
    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;
    // Whether an edit can be undone or redone, as undoAvailable() and redoAvailable() said last.
    bool canUndo() const { return m_canUndo; }
    bool canRedo() const { return m_canRedo; }

protected:
    void resizeEvent(QResizeEvent *event) override;
    void focusInEvent(QFocusEvent *event) override;

signals:
    void focused();

private:
    void fit();

    bool m_canUndo = false;
    bool m_canRedo = false;
};

// A label over a text field.
class FormWidget : public QWidget {
    Q_OBJECT
public:
    FormWidget(const QString &label, bool editable, QWidget *parent = nullptr);
    QLabel *label() const { return m_label; }
    FormatTextEdit *editor() const { return m_editor; }

private:
    QLabel *m_label;
    FormatTextEdit *m_editor;
};

class MessageEditor : public QScrollArea {
    Q_OBJECT
public:
    explicit MessageEditor(MultiDataModel *data, QWidget *parent = nullptr);

    // Shows `message` of `context` (-1 for none).
    void showMessage(int context, int message);
    int context() const { return m_context; }
    int message() const { return m_message; }

    // The language whose fields have, or last had, the focus; -1 if none.
    int currentModel() const { return m_currentModel; }
    // The text field with the focus, or that last had it, for the Edit menu.
    FormatTextEdit *currentEditor() const;
    // Gives the focus to the first translation field of `model`.
    void focusTranslation(int model);
    // The translation field with the focus, or that last had it: its language and plural form; -1 if none.
    int currentForm() const { return m_currentForm; }
    // Replaces the text of the current translation field (Copy from source text).
    void setCurrentTranslation(const QString &text);

signals:
    void currentModelChanged(int model);
    void editorChanged(); // for the Edit menu: undo, redo, copy available

private:
    struct Language {
        QWidget *box = nullptr;
        QList<FormWidget *> forms;
        FormWidget *comment = nullptr;
    };

    void rebuild();
    void refresh();
    void editorFocused(int model, int form, FormatTextEdit *editor);

    MultiDataModel *m_data;
    int m_context = -1;
    int m_message = -1;
    int m_currentModel = -1;
    int m_currentForm = -1;
    FormatTextEdit *m_currentEditor = nullptr;
    bool m_updating = false;
    QWidget *m_content;
    QVBoxLayout *m_layout;
    FormWidget *m_source;
    FormWidget *m_pluralSource;
    FormWidget *m_comments;
    QCheckBox *m_ncr;
    QList<Language> m_languages;
};

} // namespace NtLinguistApp
