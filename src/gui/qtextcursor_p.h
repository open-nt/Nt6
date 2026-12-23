// MIT License - see LICENSE
#pragma once

#include <QtCore/qobject.h>
#include <QtGui/qtextcursor.h>

class QTextDocument;

namespace QtPrivate {

// An editor that keeps its own text, as QPlainTextEdit does, and moves and edits for the cursors that work on it.
// Nt Widgets makes one a child of each such editor; a cursor of the editor points to it.
class TextCursorEditor : public QObject {
public:
    explicit TextCursorEditor(QObject *editor) : QObject(editor) {}
    ~TextCursorEditor() override;
    TextCursorEditor(const TextCursorEditor &) = delete;
    TextCursorEditor &operator=(const TextCursorEditor &) = delete;

    // A cursor of this editor.
    QTextCursor cursor(int position, int anchor) { return QTextCursor(this, position, anchor); }

    virtual QString text() const = 0;
    // Where `operation` moves a cursor at `position`, `n` times.
    virtual int moved(int position, QTextCursor::MoveOperation operation, int n) const = 0;
    virtual int blockOf(int position) const = 0;
    virtual int blockStart(int block) const = 0;
    virtual int blockEnd(int block) const = 0;
    virtual int wordStart(int position) const = 0;
    virtual int wordEnd(int position) const = 0;
    // The start and the end of the line, as laid out, that `position` is on.
    virtual void lineBounds(int position, int *start, int *end) const = 0;
    // The document that changes in the editor's place: that of a QTextEdit showing rich text, or showing HTML that
    // is inserted (`isHtml`). Null for a plain text editor.
    virtual QTextDocument *richDocument(bool isHtml) const = 0;
    // Replaces the characters from `from` to `to` with `text`.
    virtual void applyEdit(int from, int to, const QString &text) = 0;
    virtual void beginEditBlock() = 0;
    virtual void endEditBlock() = 0;
};

// Makes the cursors of `document` cursors of `editor`.
void setCursorEditor(QTextDocument *document, TextCursorEditor *editor);

} // namespace QtPrivate
