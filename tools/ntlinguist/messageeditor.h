// MIT License - see LICENSE
//
// The editor of the current message, under the Strings view: its source text (and plural), the developer comments,
// then for each language a tinted block with the translation (one field per plural form and length variant) and the
// translator comment.
#pragma once

#include "datamodel.h"

#include <QtWidgets/qscrollarea.h>
#include <QtWidgets/qtextedit.h>

#include <QtCore/qpointer.h>

class QCheckBox;
class QLabel;
class QToolButton;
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
    // Shows spaces as '·', tabs as '→' and the ends of lines as '¶' (View > Visualize whitespace).
    void setVisualizeWhitespace(bool on);
    // Sets the font of the text (View > Zoom), and fits the height to it.
    void setZoomFont(const QFont &font);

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

// A label over the fields of a translation or plural form: one field per length variant. With View > Length Variants
// on, a "+" before, between and after the fields adds a variant there and a "-" beside each removes it, as in Qt
// Linguist.
class FormMultiWidget : public QWidget {
    Q_OBJECT
public:
    explicit FormMultiWidget(bool editable, QWidget *parent = nullptr);
    QLabel *label() const { return m_label; }
    // Shows the variants `texts` (at least one field), without counting as an edit.
    void setVariants(const QStringList &texts);
    QStringList variants() const;
    const QList<FormatTextEdit *> &editors() const { return m_editors; }
    void setReadOnly(bool readOnly);
    void setLengthVariants(bool on);
    bool lengthVariants() const { return m_lengthVariants; }
    // Adds an empty variant before the one at `index` (the end if it is the number of fields) and focuses it.
    void insertVariant(int index);
    // Removes the variant at `index`; the only one is emptied instead.
    void removeVariant(int index);
    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

signals:
    void editorCreated(FormatTextEdit *editor);
    // A field was edited, added or removed.
    void variantsEdited();

protected:
    void resizeEvent(QResizeEvent *event) override;
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    FormatTextEdit *addEditor(int index);
    void syncButtons();
    void placeChildren();
    int editorsTop() const;
    void focusedEditor(FormatTextEdit *editor);

    bool m_editable;
    bool m_readOnly = false;
    bool m_lengthVariants = false;
    bool m_setting = false;
    QLabel *m_label;
    QList<FormatTextEdit *> m_editors;
    QList<QToolButton *> m_plus;  // one more than the fields
    QList<QToolButton *> m_minus; // one per field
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
    // The field of the source text.
    FormatTextEdit *sourceEditor() const { return m_source->editor(); }
    // Gives the focus to the first translation field of `model`.
    void focusTranslation(int model);
    // The translation field with the focus, or that last had it: its language and plural form; -1 if none.
    int currentForm() const { return m_currentForm; }
    // Replaces the text of the current translation field (Copy from source text).
    void setCurrentTranslation(const QString &text);
    // Shows the white space of every field (View > Visualize whitespace; on at first, as in Qt Linguist).
    void setVisualizeWhitespace(bool on);
    // Shows the buttons that add and remove length variants (View > Length Variants).
    void setLengthVariants(bool on);
    // NCR mode: the translation fields show the characters that are not printable as numeric character references.
    bool ncrMode() const;
    void setNcrMode(bool on);
    // `text` with each UTF-16 unit that is not printable, other than tab and line feed, as "&#x<hex>;".
    static QString toNcr(const QString &text);
    // `text` with its numeric character references ("&#x41;", "&#65;") replaced by the characters.
    static QString fromNcr(const QString &text);
    // View > Zoom: the text fields grow or shrink by a fifth, from 7 to 32 points; resetZoom() goes back.
    void zoomIn();
    void zoomOut();
    void resetZoom();
    // The point size of the text fields.
    int zoomedPointSize() const { return static_cast<int>(m_fontSize); }
    // The unrounded point size that zooming works on, saved as Options/EditorFontsize.
    qreal fontSize() const { return m_fontSize; }
    void setFontSize(qreal size);
    // The fields of plural form `form` of language `model`, for the tests.
    FormMultiWidget *translationForm(int model, int form) const;

signals:
    void currentModelChanged(int model);
    void editorChanged(); // for the Edit menu: undo, redo, copy available

private:
    struct Language {
        QWidget *box = nullptr;
        QList<FormMultiWidget *> forms;
        FormWidget *comment = nullptr;
    };

    void rebuild();
    void refresh();
    void editorFocused(int model, int form, FormatTextEdit *editor);
    void applyZoom(FormatTextEdit *editor) const;
    void applyZoomToAll();

    MultiDataModel *m_data;
    int m_context = -1;
    int m_message = -1;
    int m_currentModel = -1;
    int m_currentForm = -1;
    QPointer<FormatTextEdit> m_currentEditor;
    bool m_updating = false;
    bool m_visualizeWhitespace = true;
    bool m_lengthVariants = false;
    qreal m_basePointSize = 9; // of the text fields at no zoom
    qreal m_fontSize = 9;      // after View > Zoom
    QWidget *m_content;
    QVBoxLayout *m_layout;
    FormWidget *m_source;
    FormWidget *m_pluralSource;
    FormWidget *m_comments;
    QCheckBox *m_ncr;
    QList<Language> m_languages;
};

} // namespace NtLinguistApp
