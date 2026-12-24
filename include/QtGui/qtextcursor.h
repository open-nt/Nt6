// MIT License - see LICENSE
#pragma once

#include <QtCore/qpointer.h>
#include <QtCore/qstring.h>
#include <QtGui/qtextdocument.h>
#include <QtGui/qtextformat.h>

class QImage;
class QTextBlock;
class QTextDocumentFragment;
class QTextDocumentPrivate;
class QTextFrame;
class QTextList;
class QTextTable;

namespace QtPrivate {
class TextCursorEditor;
}

class QTextCursor {
public:
    enum MoveMode { MoveAnchor, KeepAnchor };
    enum MoveOperation {
        NoMove,
        Start,
        Up,
        StartOfLine,
        StartOfBlock,
        StartOfWord,
        PreviousBlock,
        PreviousCharacter,
        PreviousWord,
        Left,
        WordLeft,
        End,
        Down,
        EndOfLine,
        EndOfWord,
        EndOfBlock,
        NextBlock,
        NextCharacter,
        NextWord,
        Right,
        WordRight,
        NextCell,
        PreviousCell,
        NextRow,
        PreviousRow
    };
    enum SelectionType { WordUnderCursor, LineUnderCursor, BlockUnderCursor, Document };

    QTextCursor() = default;
    explicit QTextCursor(QTextDocument *document);
    explicit QTextCursor(QTextFrame *frame);
    explicit QTextCursor(const QTextBlock &block);
    QTextCursor(const QTextCursor &other);
    QTextCursor(QTextCursor &&other) noexcept;
    QTextCursor &operator=(const QTextCursor &other);
    QTextCursor &operator=(QTextCursor &&other) noexcept;
    ~QTextCursor();
    void swap(QTextCursor &other) noexcept;

    bool isNull() const { return m_edit.isNull() && m_document.isNull(); }
    int position() const { return m_position; }
    int anchor() const { return m_anchor; }
    void setPosition(int pos, MoveMode mode = MoveAnchor);
    bool movePosition(MoveOperation operation, MoveMode mode = MoveAnchor, int n = 1);
    bool atStart() const;
    bool atEnd() const;
    bool atBlockStart() const;
    bool atBlockEnd() const;
    int blockNumber() const;
    int columnNumber() const;
    int positionInBlock() const { return columnNumber(); }
    bool keepPositionOnInsert() const { return m_keepPositionOnInsert; }
    void setKeepPositionOnInsert(bool b) { m_keepPositionOnInsert = b; }
    int verticalMovementX() const { return m_verticalMovementX; }
    void setVerticalMovementX(int x) { m_verticalMovementX = x; }
    bool visualNavigation() const { return m_visualNavigation; }
    void setVisualNavigation(bool b) { m_visualNavigation = b; }

    bool hasSelection() const { return m_position != m_anchor; }
    bool hasComplexSelection() const;
    int selectionStart() const { return m_position < m_anchor ? m_position : m_anchor; }
    int selectionEnd() const { return m_position < m_anchor ? m_anchor : m_position; }
    QString selectedText() const;
    QTextDocumentFragment selection() const;
    void selectedTableCells(int *firstRow, int *numRows, int *firstColumn, int *numColumns) const;
    void clearSelection();
    void select(SelectionType selection);

    QTextBlock block() const;
    QTextCharFormat charFormat() const;
    void setCharFormat(const QTextCharFormat &format);
    void mergeCharFormat(const QTextCharFormat &modifier);
    QTextBlockFormat blockFormat() const;
    void setBlockFormat(const QTextBlockFormat &format);
    void mergeBlockFormat(const QTextBlockFormat &modifier);
    QTextCharFormat blockCharFormat() const;
    void setBlockCharFormat(const QTextCharFormat &format);
    void mergeBlockCharFormat(const QTextCharFormat &modifier);

    void insertText(const QString &text);
    void insertText(const QString &text, const QTextCharFormat &format);
    void insertHtml(const QString &html);
    void insertMarkdown(const QString &markdown,
                        QTextDocument::MarkdownFeatures features = QTextDocument::MarkdownDialectGitHub);
    void insertFragment(const QTextDocumentFragment &fragment);
    void insertImage(const QTextImageFormat &format);
    void insertImage(const QString &name);
    void insertImage(const QImage &image, const QString &name = QString());
    void insertBlock();
    void insertBlock(const QTextBlockFormat &format);
    void insertBlock(const QTextBlockFormat &format, const QTextCharFormat &charFormat);
    QTextList *insertList(const QTextListFormat &format);
    QTextList *insertList(QTextListFormat::Style style);
    QTextList *createList(const QTextListFormat &format);
    QTextList *createList(QTextListFormat::Style style);
    QTextList *currentList() const;
    QTextTable *insertTable(int rows, int columns, const QTextTableFormat &format);
    QTextTable *insertTable(int rows, int columns);
    QTextTable *currentTable() const;
    QTextFrame *currentFrame() const;
    void removeSelectedText();
    void deleteChar();
    void deletePreviousChar();
    void beginEditBlock();
    void joinPreviousEditBlock();
    void endEditBlock();
    QTextDocument *document() const;

    bool isCopyOf(const QTextCursor &other) const;
    bool operator==(const QTextCursor &other) const {
        return m_edit == other.m_edit && m_document == other.m_document && m_position == other.m_position &&
               m_anchor == other.m_anchor;
    }
    bool operator!=(const QTextCursor &other) const { return !(*this == other); }
    bool operator<(const QTextCursor &other) const { return m_position < other.m_position; }
    bool operator<=(const QTextCursor &other) const { return m_position <= other.m_position; }
    bool operator>(const QTextCursor &other) const { return m_position > other.m_position; }
    bool operator>=(const QTextCursor &other) const { return m_position >= other.m_position; }

private:
    friend class QTextDocumentPrivate;
    friend class QtPrivate::TextCursorEditor;
    QTextCursor(QObject *editor, int position, int anchor);
    QtPrivate::TextCursorEditor *editor() const;
    QString text() const; // the text of the editor or of the document
    int lastPosition() const;
    void replaceSelection(const QString &fragment, bool isHtml);
    void attach();
    void detach();
    // Follows a change of the document: from `from`, `removed` characters gave way to `added` others.
    void adjust(int from, int removed, int added);

    QPointer<QObject> m_edit;
    QPointer<QTextDocument> m_document;
    int m_position = 0;
    int m_anchor = 0;
    int m_verticalMovementX = -1;
    QTextCharFormat m_charFormat; // the format for text typed next, set while there is no selection
    bool m_hasCharFormat = false;
    bool m_keepPositionOnInsert = false;
    bool m_visualNavigation = false;
    bool m_attached = false;
    unsigned m_copyId = 0; // the same in a cursor and its copies, for isCopyOf()
};

// A selection that QAbstractTextDocumentLayout::draw() draws: the text that `cursor` selects, in `format`.
struct QAbstractTextDocumentLayout::Selection {
    QTextCursor cursor;
    QTextCharFormat format;
};
