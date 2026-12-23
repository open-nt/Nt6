// MIT License - see LICENSE
#include <QtGui/qtextcursor.h>

#include <QtGui/qimage.h>
#include <QtGui/qtextdocumentfragment.h>
#include <QtGui/qtextlist.h>
#include <QtGui/qtexttable.h>

#include "qtextcursor_p.h"
#include "qtextdocument_p.h"

#include <algorithm>
#include <atomic>

/*!
    \class QTextCursor
    \inmodule QtGui
    \brief The QTextCursor class is a position in a QTextDocument, or in the text of a QPlainTextEdit, with a
    selection, which can move through the text and change it.

    A cursor has a position, and an anchor: the selection is the text between them. A cursor of a document edits
    its rich text: it inserts text, HTML, Markdown, fragments, images, lists and tables, and changes the character
    and paragraph formats of what it selects.

    \code
    QTextDocument document;
    QTextCursor cursor(&document);
    cursor.insertText("Status: ");
    QTextCharFormat bold;
    bold.setFontWeight(QFont::Bold);
    cursor.insertText("ready", bold);
    cursor.insertBlock();
    QTextList *list = cursor.createList(QTextListFormat::ListDecimal);
    cursor.insertText("first item");
    \endcode

    Positions count the characters from the start of the document; the end of a paragraph counts as one. The
    cursors of a document follow its changes: one after a change moves with the text, and one in text that was
    removed goes to where it was. The changes are recorded for QTextDocument::undo(); beginEditBlock() and
    endEditBlock() make one step of several.

    A cursor of a QPlainTextEdit, from QPlainTextEdit::textCursor(), moves through the text of the editor as it is
    laid out, and changes it at once; give it back with QPlainTextEdit::setTextCursor():

    \code
    QTextCursor cursor = edit->textCursor();
    cursor.movePosition(QTextCursor::EndOfBlock);
    cursor.insertText(" (done)");
    cursor.select(QTextCursor::BlockUnderCursor);
    edit->setTextCursor(cursor);
    \endcode

    \differences
    A table is a run of paragraphs whose cells are parted by tab characters: text typed into a cell keeps a tab as a
    space and a new paragraph as a line break, cells cannot be merged, and there are no other frames to insert.
    A cursor of a document moves by paragraphs, as nothing is laid out: \c Up and \c Down go to the paragraph before
    and after, in the same column if they can. visualNavigation() and verticalMovementX() are kept and do nothing.
    A cursor of a QPlainTextEdit has no character formats, and a cursor of a QTextEdit that shows rich text
    changes its document.
    \enddifferences

    \sa QTextDocument, QTextDocumentFragment, QPlainTextEdit
*/

/*!
    \enum QTextCursor::MoveMode

    This enum says what happens to the anchor when the cursor moves.

    \value MoveAnchor The anchor moves with the cursor: there is no selection.
    \value KeepAnchor The anchor stays, so the text that the cursor passed is selected.
*/

/*!
    \enum QTextCursor::MoveOperation

    This enum says where movePosition() moves the cursor.

    \value NoMove It stays.
    \value Start The start of the text.
    \value Up One line up, in the same column if it can.
    \value StartOfLine The start of the line that is shown, which is a part of a block if the text wraps.
    \value StartOfBlock The start of the block.
    \value StartOfWord The start of the word.
    \value PreviousBlock The start of the previous block.
    \value PreviousCharacter The character before.
    \value PreviousWord The start of the word before.
    \value Left One character to the left.
    \value WordLeft The start of the word before.
    \value End The end of the text.
    \value Down One line down, in the same column if it can.
    \value EndOfLine The end of the line that is shown.
    \value EndOfWord The end of the word.
    \value EndOfBlock The end of the block.
    \value NextBlock The start of the next block.
    \value NextCharacter The next character.
    \value NextWord The start of the next word.
    \value Right One character to the right.
    \value WordRight The start of the next word.
    \value NextCell The start of the next cell of the table, if the cursor is in one.
    \value PreviousCell The start of the cell before, if the cursor is in a table.
    \value NextRow The first cell of the next row of the table.
    \value PreviousRow The first cell of the row before.
*/

/*!
    \enum QTextCursor::SelectionType

    This enum says what select() selects.

    \value WordUnderCursor The word at the cursor.
    \value LineUnderCursor The line at the cursor, as it is shown; the block in a document.
    \value BlockUnderCursor The block at the cursor.
    \value Document All the text.
*/

/*!
    \fn QTextCursor::QTextCursor()

    Constructs a null cursor, which is in no document.
*/

namespace {

unsigned newCopyId() {
    static std::atomic<unsigned> next{1};
    return next++;
}

bool isWordCharacter(QChar c) { return c.isLetterOrNumber() || c == QChar('_'); }

// The document that a cursor's changes go to: its own, or the rich text document of its editor.
QTextDocument *targetDocument(QTextDocument *document, const QtPrivate::TextCursorEditor *edit, bool isHtml) {
    if (edit)
        return edit->richDocument(isHtml);
    return document;
}

// The format of the text before `position` of `d`, or after it at the start of a block, or the block's own; not
// that of an image.
QTextCharFormat formatBefore(const QTextDocumentPrivate *d, int position) {
    std::size_t block = 0;
    int offset = 0;
    d->locate(position, &block, &offset);
    const QtPrivate::TextBlockData &b = d->blocks[block];
    QTextCharFormat format = b.charFormat;
    if (offset > 0)
        format.merge(QTextDocumentPrivate::formatAt(b, offset - 1));
    else if (!b.text.isEmpty())
        format.merge(QTextDocumentPrivate::formatAt(b, 0));
    if (format.isImageFormat()) {
        for (const int property :
             {int(QTextFormat::ObjectType), int(QTextFormat::ImageName), int(QTextFormat::ImageTitle),
              int(QTextFormat::ImageAltText), int(QTextFormat::ImageWidth), int(QTextFormat::ImageHeight),
              int(QTextFormat::ImageQuality)})
            format.clearProperty(property);
    }
    return format;
}

// The first and last block of the selection of `cursor` in `d`.
void selectedBlocks(const QTextDocumentPrivate *d, const QTextCursor &cursor, std::size_t *first, std::size_t *last) {
    int offset = 0;
    d->locate(cursor.selectionStart(), first, &offset);
    d->locate(cursor.selectionEnd(), last, &offset);
}

// Whether the character at `pos` of `d` parts the cells of a table, or a row of one from a block next to it,
// which deleting one character does not remove.
bool isTableBoundary(const QTextDocumentPrivate *d, int pos) {
    std::size_t block = 0;
    int offset = 0;
    d->locate(pos, &block, &offset);
    const QtPrivate::TextBlockData &b = d->blocks[block];
    if (offset < static_cast<int>(b.text.size()))
        return b.table >= 0 && b.text.at(offset) == QChar('\t');
    // The end of the block: the paragraph separator.
    const bool next = block + 1 < d->blocks.size() && d->blocks[block + 1].table >= 0;
    return b.table >= 0 || next;
}

} // namespace

QTextCursor::QTextCursor(QObject *editor, int position, int anchor)
    : m_edit(editor), m_position(position), m_anchor(anchor), m_copyId(newCopyId()) {}

/*!
    Constructs a cursor at the start of \a document. The cursor of the document of a QPlainTextEdit is a cursor of
    the editor.
*/
QTextCursor::QTextCursor(QTextDocument *document) {
    if (!document)
        return;
    m_copyId = newCopyId();
    QTextDocumentPrivate *d = QTextDocumentPrivate::get(document);
    if (d->cursorEditor) {
        m_edit = d->cursorEditor;
        return;
    }
    m_document = document;
    attach();
}

/*!
    Constructs a cursor at the start of \a frame.
*/
QTextCursor::QTextCursor(QTextFrame *frame) : QTextCursor(frame ? frame->document() : nullptr) {
    if (frame)
        setPosition(frame->firstPosition());
}

/*!
    Constructs a cursor at the start of \a block.
*/
QTextCursor::QTextCursor(const QTextBlock &block) : QTextCursor(const_cast<QTextDocument *>(block.document())) {
    if (block.isValid())
        setPosition(block.position());
}

/*!
    Constructs a copy of \a other, at the same place, which follows the changes of the document on its own.
*/
QTextCursor::QTextCursor(const QTextCursor &other)
    : m_edit(other.m_edit), m_document(other.m_document), m_position(other.m_position), m_anchor(other.m_anchor),
      m_verticalMovementX(other.m_verticalMovementX), m_charFormat(other.m_charFormat),
      m_hasCharFormat(other.m_hasCharFormat), m_keepPositionOnInsert(other.m_keepPositionOnInsert),
      m_visualNavigation(other.m_visualNavigation), m_copyId(other.m_copyId) {
    attach();
}

/*!
    Constructs a cursor that takes the place of \a other, which becomes null.
*/
QTextCursor::QTextCursor(QTextCursor &&other) noexcept
    : m_edit(other.m_edit), m_document(other.m_document), m_position(other.m_position), m_anchor(other.m_anchor),
      m_verticalMovementX(other.m_verticalMovementX), m_charFormat(std::move(other.m_charFormat)),
      m_hasCharFormat(other.m_hasCharFormat), m_keepPositionOnInsert(other.m_keepPositionOnInsert),
      m_visualNavigation(other.m_visualNavigation), m_attached(other.m_attached), m_copyId(other.m_copyId) {
    // This cursor takes the place of the other in the list of the document.
    if (m_attached && m_document) {
        std::vector<QTextCursor *> &list = QTextDocumentPrivate::get(m_document)->cursors;
        std::replace(list.begin(), list.end(), &other, this);
    }
    other.m_attached = false;
    other.m_document = nullptr;
    other.m_edit = nullptr;
}

/*!
    Makes this cursor a copy of \a other, and returns it.
*/
QTextCursor &QTextCursor::operator=(const QTextCursor &other) {
    if (this == &other)
        return *this;
    QTextCursor copy(other);
    swap(copy);
    return *this;
}

/*!
    Makes this cursor take the place of \a other, which becomes null, and returns it.
*/
QTextCursor &QTextCursor::operator=(QTextCursor &&other) noexcept {
    if (this == &other)
        return *this;
    QTextCursor moved(std::move(other));
    swap(moved);
    return *this;
}

/*!
    Destroys the cursor.
*/
QTextCursor::~QTextCursor() { detach(); }

/*!
    Swaps this cursor with \a other.
*/
void QTextCursor::swap(QTextCursor &other) noexcept {
    if (this == &other)
        return;
    // The lists of the documents point to the objects: each entry goes to the other cursor.
    QTextDocument *mine = m_attached ? m_document.data() : nullptr;
    QTextDocument *theirs = other.m_attached ? other.m_document.data() : nullptr;
    if (mine != theirs) {
        if (mine) {
            std::vector<QTextCursor *> &list = QTextDocumentPrivate::get(mine)->cursors;
            std::replace(list.begin(), list.end(), this, &other);
        }
        if (theirs) {
            std::vector<QTextCursor *> &list = QTextDocumentPrivate::get(theirs)->cursors;
            const auto it = std::find(list.begin(), list.end(), &other);
            if (it != list.end())
                *it = this;
        }
    }
    std::swap(m_edit, other.m_edit);
    std::swap(m_document, other.m_document);
    std::swap(m_position, other.m_position);
    std::swap(m_anchor, other.m_anchor);
    std::swap(m_verticalMovementX, other.m_verticalMovementX);
    std::swap(m_charFormat, other.m_charFormat);
    std::swap(m_hasCharFormat, other.m_hasCharFormat);
    std::swap(m_keepPositionOnInsert, other.m_keepPositionOnInsert);
    std::swap(m_visualNavigation, other.m_visualNavigation);
    std::swap(m_attached, other.m_attached);
    std::swap(m_copyId, other.m_copyId);
}

void QTextCursor::attach() {
    if (m_document && !m_attached) {
        QTextDocumentPrivate::get(m_document)->cursors.push_back(this);
        m_attached = true;
    }
}

void QTextCursor::detach() {
    if (m_attached && m_document) {
        std::vector<QTextCursor *> &list = QTextDocumentPrivate::get(m_document)->cursors;
        list.erase(std::remove(list.begin(), list.end(), this), list.end());
    }
    m_attached = false;
}

void QTextCursor::adjust(int from, int removed, int added) {
    const auto move = [&](int p) {
        if (removed == 0) {
            if (p > from || (p == from && !m_keepPositionOnInsert))
                return p + added;
            return p;
        }
        if (p >= from + removed)
            return p - removed + added;
        return p > from ? from : p;
    };
    m_position = move(m_position);
    m_anchor = move(m_anchor);
}

QtPrivate::TextCursorEditor *QTextCursor::editor() const {
    return static_cast<QtPrivate::TextCursorEditor *>(m_edit.data());
}

QString QTextCursor::text() const {
    if (const QtPrivate::TextCursorEditor *edit = editor())
        return edit->text();
    return m_document ? m_document->toRawText() : QString();
}

int QTextCursor::lastPosition() const {
    if (const QtPrivate::TextCursorEditor *edit = editor())
        return static_cast<int>(edit->text().size());
    return m_document ? m_document->characterCount() - 1 : 0;
}

void QTextCursor::replaceSelection(const QString &fragment, bool isHtml) {
    const int from = selectionStart(), to = selectionEnd();
    QtPrivate::TextCursorEditor *edit = editor();
    if (QTextDocument *document = targetDocument(m_document, edit, isHtml)) {
        QTextCharFormat format;
        if (!isHtml && !fragment.isEmpty() && !edit)
            format = charFormat();
        m_position = m_anchor =
            QTextDocumentPrivate::get(document)->replace(from, to, fragment, isHtml, format, edit ? nullptr : this);
        return;
    }
    if (!edit)
        return;
    QString plain = fragment;
    if (isHtml) {
        QTextDocument converter;
        converter.setHtml(fragment);
        plain = converter.toPlainText();
    }
    edit->applyEdit(from, to, plain);
    m_position = m_anchor = from + static_cast<int>(plain.size());
}

/*!
    \fn bool QTextCursor::isNull() const

    Returns \c true if the cursor is in no document or editor, or its document or editor was deleted.
*/

/*!
    \fn int QTextCursor::position() const

    Returns the position of the cursor, which is the end of the selection that moves.
*/

/*!
    \fn int QTextCursor::anchor() const

    Returns the position of the other end of the selection, which is the position if there is no selection.
*/

/*!
    Moves the cursor to \a pos, which is brought into the text. The anchor moves too if \a mode is \c MoveAnchor, and
    otherwise the text between it and the new position is selected.
*/
void QTextCursor::setPosition(int pos, MoveMode mode) {
    if (isNull())
        return;
    const int target = std::clamp(pos, 0, lastPosition());
    if (target != m_position)
        m_hasCharFormat = false;
    m_position = target;
    if (mode == MoveAnchor)
        m_anchor = m_position;
}

/*!
    Moves the cursor by \a operation, \a n times for the operations that can repeat. Returns \c true if the cursor moved.
    With \c KeepAnchor for \a mode, the text that it passes is selected.
*/
bool QTextCursor::movePosition(MoveOperation operation, MoveMode mode, int n) {
    if (isNull())
        return false;
    int target = m_position;
    if (const QtPrivate::TextCursorEditor *edit = editor()) {
        target = edit->moved(m_position, operation, std::max(1, n));
    } else {
        const QTextDocumentPrivate *d = QTextDocumentPrivate::get(m_document);
        const int last = lastPosition();
        for (int i = 0; i < std::max(1, n); ++i) {
            std::size_t block = 0;
            int offset = 0;
            d->locate(target, &block, &offset);
            const QString &text = d->blocks[block].text;
            const int start = target - offset;
            const int length = static_cast<int>(text.size());
            switch (operation) {
            case Start:
                target = 0;
                break;
            case End:
                target = last;
                break;
            case StartOfLine:
            case StartOfBlock:
                target = start;
                break;
            case EndOfLine:
            case EndOfBlock:
                target = start + length;
                break;
            case PreviousCharacter:
            case Left:
                target = std::max(0, target - 1);
                break;
            case NextCharacter:
            case Right:
                target = std::min(last, target + 1);
                break;
            case PreviousBlock:
                target = block > 0 ? d->blockPosition(block - 1) : 0;
                break;
            case NextBlock:
                target = block + 1 < d->blocks.size() ? start + length + 1 : last;
                break;
            case Up:
                if (block > 0)
                    target = d->blockPosition(block - 1) +
                             std::min(offset, static_cast<int>(d->blocks[block - 1].text.size()));
                else
                    target = 0;
                break;
            case Down:
                if (block + 1 < d->blocks.size())
                    target = start + length + 1 + std::min(offset, static_cast<int>(d->blocks[block + 1].text.size()));
                else
                    target = last;
                break;
            case StartOfWord:
            case PreviousWord:
            case WordLeft: {
                int o = offset;
                if (o == 0 && operation != StartOfWord) {
                    target = std::max(0, target - 1);
                    break;
                }
                if (operation != StartOfWord)
                    while (o > 0 && !isWordCharacter(text.at(o - 1)))
                        --o;
                while (o > 0 && isWordCharacter(text.at(o - 1)))
                    --o;
                target = start + o;
                break;
            }
            case EndOfWord: {
                int o = offset;
                while (o < length && isWordCharacter(text.at(o)))
                    ++o;
                target = start + o;
                break;
            }
            case NextWord:
            case WordRight: {
                int o = offset;
                if (o == length) {
                    target = std::min(last, target + 1);
                    break;
                }
                while (o < length && isWordCharacter(text.at(o)))
                    ++o;
                while (o < length && !isWordCharacter(text.at(o)))
                    ++o;
                target = start + o;
                break;
            }
            case NextCell:
            case PreviousCell:
            case NextRow:
            case PreviousRow: {
                const int t = d->blocks[block].table;
                if (t < 0)
                    break;
                const std::vector<int> starts = QTextDocumentPrivate::cellStarts(d->blocks[block]);
                std::size_t cell = 0;
                while (cell + 2 < starts.size() && starts[cell + 1] <= offset)
                    ++cell;
                const QtPrivate::TextTableData &info = d->tables[static_cast<std::size_t>(t)];
                const int row = static_cast<int>(block);
                if (operation == NextCell) {
                    if (cell + 2 < starts.size())
                        target = start + starts[cell + 1];
                    else if (row < info.last)
                        target = start + length + 1;
                } else if (operation == PreviousCell) {
                    if (cell > 0) {
                        target = start + starts[cell - 1];
                    } else if (row > info.first) {
                        const std::vector<int> above = QTextDocumentPrivate::cellStarts(d->blocks[block - 1]);
                        target = d->blockPosition(block - 1) + above[above.size() - 2];
                    }
                } else if (operation == NextRow) {
                    if (row < info.last)
                        target = start + length + 1;
                } else if (row > info.first) {
                    target = d->blockPosition(block - 1);
                }
                break;
            }
            case NoMove:
                break;
            }
        }
    }
    const bool changed = target != m_position;
    if (changed)
        m_hasCharFormat = false;
    m_position = target;
    if (mode == MoveAnchor)
        m_anchor = m_position;
    return changed;
}

/*!
    Returns \c true if the cursor is at the start of the text.
*/
bool QTextCursor::atStart() const { return m_position == 0; }

/*!
    Returns \c true if the cursor is at the end of the text.
*/
bool QTextCursor::atEnd() const { return !isNull() && m_position == lastPosition(); }

/*!
    Returns \c true if the cursor is at the start of a block.
*/
bool QTextCursor::atBlockStart() const { return columnNumber() == 0; }

/*!
    Returns \c true if the cursor is at the end of a block.
*/
bool QTextCursor::atBlockEnd() const {
    if (const QtPrivate::TextCursorEditor *edit = editor())
        return m_position == edit->blockEnd(edit->blockOf(m_position));
    if (!m_document)
        return false;
    const QTextDocumentPrivate *d = QTextDocumentPrivate::get(m_document);
    std::size_t block = 0;
    int offset = 0;
    d->locate(m_position, &block, &offset);
    return offset == static_cast<int>(d->blocks[block].text.size());
}

/*!
    Returns the number of the block that the cursor is in, from 0.
*/
int QTextCursor::blockNumber() const {
    if (const QtPrivate::TextCursorEditor *edit = editor())
        return edit->blockOf(m_position);
    if (!m_document)
        return 0;
    std::size_t block = 0;
    int offset = 0;
    QTextDocumentPrivate::get(m_document)->locate(m_position, &block, &offset);
    return static_cast<int>(block);
}

/*!
    Returns the number of characters between the start of the block and the cursor.
*/
int QTextCursor::columnNumber() const {
    if (const QtPrivate::TextCursorEditor *edit = editor())
        return m_position - edit->blockStart(edit->blockOf(m_position));
    if (!m_document)
        return 0;
    std::size_t block = 0;
    int offset = 0;
    QTextDocumentPrivate::get(m_document)->locate(m_position, &block, &offset);
    return offset;
}

/*!
    \fn int QTextCursor::positionInBlock() const

    Returns the same as columnNumber().
*/

/*!
    \fn bool QTextCursor::keepPositionOnInsert() const

    Returns \c true if the cursor stays where it is when another cursor inserts text at its position.

    \sa setKeepPositionOnInsert()
*/

/*!
    \fn void QTextCursor::setKeepPositionOnInsert(bool b)

    Makes the cursor stay before text that another cursor inserts at its position, if \a b is \c true; by default it
    moves after the text.
*/

/*!
    \fn int QTextCursor::verticalMovementX() const

    Returns the x coordinate that moving up and down keeps, or -1; Nt keeps the column instead.
*/

/*!
    \fn void QTextCursor::setVerticalMovementX(int x)

    Sets the x coordinate that moving up and down keeps to \a x.
*/

/*!
    \fn bool QTextCursor::visualNavigation() const

    Returns \c true if the cursor moves over the characters as they are shown; Nt moves through the text in order.
*/

/*!
    \fn void QTextCursor::setVisualNavigation(bool b)

    Sets whether the cursor moves over the characters as they are shown to \a b.
*/

/*!
    \fn bool QTextCursor::hasSelection() const

    Returns \c true if the cursor has selected text.
*/

/*!
    Returns \c true if the selection is a range of cells of a table rather than text.
*/
bool QTextCursor::hasComplexSelection() const {
    int row = -1, rows = 0, column = -1, columns = 0;
    selectedTableCells(&row, &rows, &column, &columns);
    return row >= 0 && rows * columns > 1;
}

/*!
    \fn int QTextCursor::selectionStart() const

    Returns the start of the selection: the smaller of the position and the anchor.
*/

/*!
    \fn int QTextCursor::selectionEnd() const

    Returns the end of the selection: the larger of the position and the anchor.
*/

/*!
    Returns the selected text, without its formats. Between the blocks of a document is U+2029, the paragraph
    separator; between the lines of an editor is a new line.

    \sa selection()
*/
QString QTextCursor::selectedText() const { return text().mid(selectionStart(), selectionEnd() - selectionStart()); }

/*!
    Returns the selected text with its formats, as a fragment that insertFragment() inserts elsewhere.
*/
QTextDocumentFragment QTextCursor::selection() const {
    QTextDocumentFragment fragment;
    const QTextDocument *source = targetDocument(m_document, editor(), false);
    auto copy = std::make_shared<QTextDocument>();
    QTextDocumentPrivate *c = QTextDocumentPrivate::get(copy.get());
    if (source) {
        const QTextDocumentPrivate *d = QTextDocumentPrivate::get(source);
        c->resources = d->resources;
        QtPrivate::TextFragmentData data = d->copyRange(selectionStart(), selectionEnd());
        c->parsedTables = std::move(data.tables);
        c->setBlocks(std::move(data.blocks));
    } else {
        copy->setPlainText(selectedText());
    }
    fragment.m_document = std::move(copy);
    return fragment;
}

/*!
    Sets \a firstRow, \a numRows, \a firstColumn and \a numColumns to the cells of a table that the selection
    covers, if it starts and ends in different cells of the same table; otherwise to -1 and 0.
*/
void QTextCursor::selectedTableCells(int *firstRow, int *numRows, int *firstColumn, int *numColumns) const {
    if (firstRow)
        *firstRow = -1;
    if (numRows)
        *numRows = 0;
    if (firstColumn)
        *firstColumn = -1;
    if (numColumns)
        *numColumns = 0;
    const QTextTable *table = currentTable();
    if (!table || !hasSelection())
        return;
    const QTextTableCell a = table->cellAt(selectionStart()), b = table->cellAt(selectionEnd());
    if (!a.isValid() || !b.isValid() || a == b)
        return;
    const int r0 = std::min(a.row(), b.row()), r1 = std::max(a.row(), b.row());
    const int c0 = std::min(a.column(), b.column()), c1 = std::max(a.column(), b.column());
    if (firstRow)
        *firstRow = r0;
    if (numRows)
        *numRows = r1 - r0 + 1;
    if (firstColumn)
        *firstColumn = c0;
    if (numColumns)
        *numColumns = c1 - c0 + 1;
}

/*!
    Removes the selection, leaving the cursor where it is.
*/
void QTextCursor::clearSelection() { m_anchor = m_position; }

/*!
    Selects the text that \a selection says: the cursor is at the end of it, and the anchor at the start.
*/
void QTextCursor::select(SelectionType selection) {
    if (isNull())
        return;
    int start = m_position, end = m_position;
    if (const QtPrivate::TextCursorEditor *edit = editor()) {
        switch (selection) {
        case WordUnderCursor:
            start = edit->wordStart(m_position);
            end = edit->wordEnd(m_position);
            break;
        case LineUnderCursor:
            edit->lineBounds(m_position, &start, &end);
            break;
        case BlockUnderCursor:
            start = edit->blockStart(edit->blockOf(m_position));
            end = edit->blockEnd(edit->blockOf(m_position));
            break;
        case Document:
            start = 0;
            end = static_cast<int>(edit->text().size());
            break;
        }
    } else {
        const QTextDocumentPrivate *d = QTextDocumentPrivate::get(m_document);
        std::size_t block = 0;
        int offset = 0;
        d->locate(m_position, &block, &offset);
        const QString &text = d->blocks[block].text;
        const int blockStart = m_position - offset;
        switch (selection) {
        case WordUnderCursor: {
            int s = offset, e = offset;
            while (s > 0 && isWordCharacter(text.at(s - 1)))
                --s;
            while (e < static_cast<int>(text.size()) && isWordCharacter(text.at(e)))
                ++e;
            start = blockStart + s;
            end = blockStart + e;
            break;
        }
        case LineUnderCursor:
        case BlockUnderCursor:
            start = blockStart;
            end = blockStart + static_cast<int>(text.size());
            break;
        case Document:
            start = 0;
            end = lastPosition();
            break;
        }
    }
    m_anchor = start;
    m_position = end;
    m_hasCharFormat = false;
}

/*!
    Returns the block that the cursor is in, or an invalid block for a cursor of an editor.
*/
QTextBlock QTextCursor::block() const {
    if (!m_document)
        return QTextBlock();
    std::size_t block = 0;
    int offset = 0;
    QTextDocumentPrivate::get(m_document)->locate(m_position, &block, &offset);
    return QTextBlock(m_document, static_cast<int>(block));
}

/*!
    Returns the character format of the text before the cursor, or of the text after it at the start of a block,
    which is the format that insertText() gives the text it inserts. Without a selection, a format set with
    setCharFormat() or mergeCharFormat() is returned until the cursor moves.

    \sa setCharFormat(), blockCharFormat()
*/
QTextCharFormat QTextCursor::charFormat() const {
    if (m_hasCharFormat)
        return m_charFormat;
    const QTextDocument *document = targetDocument(m_document, editor(), false);
    return document ? formatBefore(QTextDocumentPrivate::get(document), m_position) : QTextCharFormat();
}

/*!
    Sets the character format of the selected text to \a format. Without a selection, \a format is the format of
    the text that the cursor inserts next.

    \code
    QTextCharFormat link;
    link.setAnchor(true);
    link.setAnchorHref("https://open-nt.org");
    link.setFontUnderline(true);
    cursor.setCharFormat(link);
    \endcode

    \sa mergeCharFormat()
*/
void QTextCursor::setCharFormat(const QTextCharFormat &format) {
    QTextDocument *document = targetDocument(m_document, editor(), false);
    if (!document)
        return;
    if (!hasSelection()) {
        m_charFormat = format;
        m_hasCharFormat = true;
        return;
    }
    QTextDocumentPrivate::get(document)->applyCharFormat(selectionStart(), selectionEnd(), format, false,
                                                         m_document ? this : nullptr);
}

/*!
    Merges \a modifier into the character format of the selected text: its properties are set, and the others kept.
    Without a selection, it is merged into the format of the text that the cursor inserts next.

    \code
    QTextCharFormat italic;
    italic.setFontItalic(true);
    cursor.select(QTextCursor::WordUnderCursor);
    cursor.mergeCharFormat(italic);
    \endcode
*/
void QTextCursor::mergeCharFormat(const QTextCharFormat &modifier) {
    QTextDocument *document = targetDocument(m_document, editor(), false);
    if (!document)
        return;
    if (!hasSelection()) {
        QTextCharFormat format = charFormat();
        format.merge(modifier);
        m_charFormat = format;
        m_hasCharFormat = true;
        return;
    }
    QTextDocumentPrivate::get(document)->applyCharFormat(selectionStart(), selectionEnd(), modifier, true,
                                                         m_document ? this : nullptr);
}

/*!
    Returns the paragraph format of the block that the cursor is in.
*/
QTextBlockFormat QTextCursor::blockFormat() const {
    const QTextDocument *document = targetDocument(m_document, editor(), false);
    if (!document)
        return QTextBlockFormat();
    const QTextDocumentPrivate *d = QTextDocumentPrivate::get(document);
    std::size_t block = 0;
    int offset = 0;
    d->locate(m_position, &block, &offset);
    return d->blocks[block].format;
}

/*!
    Sets the paragraph format of the blocks that the selection is in, or of the block of the cursor, to \a format.
*/
void QTextCursor::setBlockFormat(const QTextBlockFormat &format) {
    QTextDocument *document = targetDocument(m_document, editor(), false);
    if (!document)
        return;
    QTextDocumentPrivate *d = QTextDocumentPrivate::get(document);
    std::size_t first = 0, last = 0;
    selectedBlocks(d, *this, &first, &last);
    d->applyBlockFormat(first, last, format, false, m_document ? this : nullptr);
}

/*!
    Merges \a modifier into the paragraph format of the blocks that the selection is in, or of the block of the
    cursor.

    \code
    QTextBlockFormat centered;
    centered.setAlignment(Qt::AlignHCenter);
    cursor.mergeBlockFormat(centered);
    \endcode
*/
void QTextCursor::mergeBlockFormat(const QTextBlockFormat &modifier) {
    QTextDocument *document = targetDocument(m_document, editor(), false);
    if (!document)
        return;
    QTextDocumentPrivate *d = QTextDocumentPrivate::get(document);
    std::size_t first = 0, last = 0;
    selectedBlocks(d, *this, &first, &last);
    d->applyBlockFormat(first, last, modifier, true, m_document ? this : nullptr);
}

/*!
    Returns the block character format of the block that the cursor is in: the format of text typed into it while
    it is empty.
*/
QTextCharFormat QTextCursor::blockCharFormat() const {
    const QTextDocument *document = targetDocument(m_document, editor(), false);
    if (!document)
        return QTextCharFormat();
    const QTextDocumentPrivate *d = QTextDocumentPrivate::get(document);
    std::size_t block = 0;
    int offset = 0;
    d->locate(m_position, &block, &offset);
    return d->blocks[block].charFormat;
}

/*!
    Sets the block character format of the blocks that the selection is in to \a format.
*/
void QTextCursor::setBlockCharFormat(const QTextCharFormat &format) {
    QTextDocument *document = targetDocument(m_document, editor(), false);
    if (!document)
        return;
    QTextDocumentPrivate *d = QTextDocumentPrivate::get(document);
    std::size_t first = 0, last = 0;
    selectedBlocks(d, *this, &first, &last);
    d->applyBlockCharFormat(first, last, format, false, m_document ? this : nullptr);
}

/*!
    Merges \a modifier into the block character format of the blocks that the selection is in.
*/
void QTextCursor::mergeBlockCharFormat(const QTextCharFormat &modifier) {
    QTextDocument *document = targetDocument(m_document, editor(), false);
    if (!document)
        return;
    QTextDocumentPrivate *d = QTextDocumentPrivate::get(document);
    std::size_t first = 0, last = 0;
    selectedBlocks(d, *this, &first, &last);
    d->applyBlockCharFormat(first, last, modifier, true, m_document ? this : nullptr);
}

/*!
    Replaces the selection with \a text, or inserts it at the cursor if there is none. The cursor is after the text.
    In a document, the text has the format of charFormat(), and a new line in it starts a block with the paragraph
    format of the block it is inserted in.
*/
void QTextCursor::insertText(const QString &text) { replaceSelection(text, false); }

/*!
    \overload

    Inserts \a text in the character \a format, in the place of the selection.
*/
void QTextCursor::insertText(const QString &text, const QTextCharFormat &format) {
    QtPrivate::TextCursorEditor *edit = editor();
    QTextDocument *document = targetDocument(m_document, edit, false);
    if (!document) {
        insertText(text);
        return;
    }
    m_position = m_anchor = QTextDocumentPrivate::get(document)->replace(selectionStart(), selectionEnd(), text, false,
                                                                         format, edit ? nullptr : this);
}

/*!
    Replaces the selection with the HTML \a html, or inserts it at the cursor, with its formats. The cursor is after
    it. In a cursor of a QTextDocument, or of a QTextEdit, the text keeps its formats; in a QPlainTextEdit the plain
    text of \a html is inserted. The HTML is read with the default style sheet of the document.

    \code
    QTextCursor cursor(edit->document());
    cursor.movePosition(QTextCursor::End);
    cursor.insertHtml("<b>Claude:</b> hello");
    \endcode
*/
void QTextCursor::insertHtml(const QString &html) { replaceSelection(html, true); }

/*!
    Replaces the selection with the Markdown \a markdown, read with \a features, or inserts it at the cursor.

    \sa QTextDocument::setMarkdown()
*/
void QTextCursor::insertMarkdown(const QString &markdown, QTextDocument::MarkdownFeatures features) {
    insertFragment(QTextDocumentFragment::fromMarkdown(markdown, features));
}

/*!
    Replaces the selection with \a fragment, with its formats, or inserts it at the cursor. The first paragraph of
    the fragment goes on in the block where it is inserted. In a QPlainTextEdit, its plain text is inserted.

    \sa selection()
*/
void QTextCursor::insertFragment(const QTextDocumentFragment &fragment) {
    if (!fragment.m_document || isNull())
        return;
    QtPrivate::TextCursorEditor *edit = editor();
    QTextDocument *document = targetDocument(m_document, edit, true);
    if (!document) {
        insertText(fragment.toPlainText());
        return;
    }
    const QTextDocumentPrivate *f = QTextDocumentPrivate::get(fragment.m_document.get());
    QtPrivate::TextFragmentData data = f->contents();
    QTextDocumentPrivate *d = QTextDocumentPrivate::get(document);
    for (auto it = f->resources.constBegin(); it != f->resources.constEnd(); ++it)
        if (!d->resources.contains(it.key()))
            d->resources.insert(it.key(), it.value());
    m_position = m_anchor =
        d->replaceWithFragment(selectionStart(), selectionEnd(), std::move(data), edit ? nullptr : this);
}

/*!
    Inserts the image of \a format in the place of the selection: one QChar::ObjectReplacementCharacter whose
    format is \a format. The document loads the image from QTextImageFormat::name() (see
    QTextDocument::resource()). An editor that shows plain text gets the character only.
*/
void QTextCursor::insertImage(const QTextImageFormat &format) {
    QtPrivate::TextCursorEditor *edit = editor();
    QTextDocument *document = targetDocument(m_document, edit, true);
    if (!document) {
        insertText(QString(QChar::ObjectReplacementCharacter));
        return;
    }
    m_position = m_anchor = QTextDocumentPrivate::get(document)->replace(selectionStart(), selectionEnd(),
                                                                         QString(QChar::ObjectReplacementCharacter),
                                                                         false, format, edit ? nullptr : this);
}

/*!
    Inserts the image of the resource \a name, at its own size.
*/
void QTextCursor::insertImage(const QString &name) {
    QTextImageFormat format;
    format.setName(name);
    insertImage(format);
}

/*!
    Adds \a image to the document as a resource called \a name (a made-up name if it is empty) and inserts it.
*/
void QTextCursor::insertImage(const QImage &image, const QString &name) {
    if (image.isNull())
        return;
    const QString resource = name.isEmpty() ? QStringLiteral("image-") + QString::number(image.cacheKey()) : name;
    if (QTextDocument *target = targetDocument(m_document, editor(), true))
        target->addResource(QTextDocument::ImageResource, QUrl(resource), QVariant::fromValue(image));
    insertImage(resource);
}

/*!
    Starts a new block at the cursor, with the paragraph format and the block character format of the block the
    cursor is in.
*/
void QTextCursor::insertBlock() { insertText(QString("\n")); }

/*!
    \overload

    Starts a new block at the cursor, with the paragraph \a format.
*/
void QTextCursor::insertBlock(const QTextBlockFormat &format) {
    insertBlock();
    setBlockFormat(format);
}

/*!
    \overload

    Starts a new block at the cursor, with the paragraph \a format and the block character format \a charFormat.
*/
void QTextCursor::insertBlock(const QTextBlockFormat &format, const QTextCharFormat &charFormat) {
    insertBlock(format);
    setBlockCharFormat(charFormat);
    setCharFormat(charFormat);
}

/*!
    Starts a new block at the cursor and makes it the first item of a new list of \a format. Returns the list.

    \sa createList()
*/
QTextList *QTextCursor::insertList(const QTextListFormat &format) {
    insertBlock();
    return createList(format);
}

/*!
    \overload

    Starts a new block at the cursor and makes it the first item of a new list of \a style.
*/
QTextList *QTextCursor::insertList(QTextListFormat::Style style) {
    QTextListFormat format;
    format.setStyle(style);
    return insertList(format);
}

/*!
    Makes the blocks of the selection, or the block of the cursor, items of a list of \a format, and returns the
    list. A list is the run of items of one style at one level, its indent; the items are numbered in order.

    \code
    QTextListFormat steps;
    steps.setStyle(QTextListFormat::ListDecimal);
    cursor.select(QTextCursor::Document);
    QTextList *list = cursor.createList(steps);
    \endcode
*/
QTextList *QTextCursor::createList(const QTextListFormat &format) {
    QTextDocument *document = targetDocument(m_document, editor(), false);
    if (!document)
        return nullptr;
    QTextDocumentPrivate *d = QTextDocumentPrivate::get(document);
    std::size_t first = 0, last = 0;
    selectedBlocks(d, *this, &first, &last);
    d->applyListFormat(first, last, format, m_document ? this : nullptr);
    return QTextBlock(document, static_cast<int>(first)).textList();
}

/*!
    \overload

    Makes the blocks of the selection items of a list of \a style.
*/
QTextList *QTextCursor::createList(QTextListFormat::Style style) {
    QTextListFormat format;
    format.setStyle(style);
    return createList(format);
}

/*!
    Returns the list that the block of the cursor is an item of, or \c nullptr.
*/
QTextList *QTextCursor::currentList() const {
    const QTextDocument *document = targetDocument(m_document, editor(), false);
    if (!document)
        return nullptr;
    const QTextDocumentPrivate *d = QTextDocumentPrivate::get(document);
    std::size_t block = 0;
    int offset = 0;
    d->locate(m_position, &block, &offset);
    return QTextBlock(document, static_cast<int>(block)).textList();
}

/*!
    Inserts a table of \a rows and \a columns, of \a format, at the cursor, which goes to its first cell. The text
    after the cursor goes after the table. Returns the table.

    \code
    QTextTable *table = cursor.insertTable(2, 3);
    cursor.insertText("Name");
    cursor.movePosition(QTextCursor::NextCell);
    cursor.insertText("Value");
    \endcode
*/
QTextTable *QTextCursor::insertTable(int rows, int columns, const QTextTableFormat &format) {
    QtPrivate::TextCursorEditor *edit = editor();
    QTextDocument *document = targetDocument(m_document, edit, true);
    if (!document || rows <= 0 || columns <= 0)
        return nullptr;
    if (hasSelection())
        removeSelectedText();
    QTextDocumentPrivate *d = QTextDocumentPrivate::get(document);
    QtPrivate::TextFragmentData table;
    QtPrivate::TextTableData info;
    info.rows = rows;
    info.columns = columns;
    info.format = format;
    info.format.setColumns(columns);
    table.tables.push_back(info);
    // The table goes between the text before the cursor and the text after it, in blocks of its own.
    table.blocks.emplace_back();
    for (int r = 0; r < rows; ++r) {
        QtPrivate::TextBlockData row;
        row.text = QString(columns - 1, QChar('\t'));
        row.table = 0;
        table.blocks.push_back(std::move(row));
    }
    table.blocks.emplace_back();
    const int at = m_position;
    std::size_t block = 0;
    int offset = 0;
    d->locate(at, &block, &offset);
    const std::size_t firstRow = block + 1;
    d->replaceWithFragment(at, at, std::move(table), edit ? nullptr : this);
    const int t = firstRow < d->blocks.size() ? d->blocks[firstRow].table : -1;
    QTextTable *made = t >= 0 ? d->tableObjects[static_cast<std::size_t>(t)] : nullptr;
    if (made)
        m_position = m_anchor = made->firstPosition();
    return made;
}

/*!
    \overload

    Inserts a table of \a rows and \a columns with a default format.
*/
QTextTable *QTextCursor::insertTable(int rows, int columns) { return insertTable(rows, columns, QTextTableFormat()); }

/*!
    Returns the table that the cursor is in, or \c nullptr.
*/
QTextTable *QTextCursor::currentTable() const {
    const QTextDocument *document = targetDocument(m_document, editor(), false);
    if (!document)
        return nullptr;
    const QTextDocumentPrivate *d = QTextDocumentPrivate::get(document);
    std::size_t block = 0;
    int offset = 0;
    d->locate(m_position, &block, &offset);
    const int t = d->blocks[block].table;
    return t >= 0 && t < static_cast<int>(d->tableObjects.size()) ? d->tableObjects[static_cast<std::size_t>(t)]
                                                                  : nullptr;
}

/*!
    Returns the frame that the cursor is in: its table, or the root frame of the document.
*/
QTextFrame *QTextCursor::currentFrame() const {
    if (QTextTable *table = currentTable())
        return table;
    QTextDocument *document = targetDocument(m_document, editor(), false);
    return document ? document->rootFrame() : nullptr;
}

/*!
    Removes the selected text, if there is some.
*/
void QTextCursor::removeSelectedText() {
    if (isNull() || !hasSelection())
        return;
    replaceSelection(QString(), false);
}

/*!
    Removes the selected text, or the character after the cursor if nothing is selected. The tabs between the cells
    of a table, and the ends of its rows, stay.
*/
void QTextCursor::deleteChar() {
    if (isNull())
        return;
    if (!hasSelection()) {
        if (m_position >= lastPosition())
            return;
        if (m_document && isTableBoundary(QTextDocumentPrivate::get(m_document), m_position))
            return;
        int end = m_position + 1;
        const QString all = text();
        if (end < static_cast<int>(all.size()) && all.at(m_position).isHighSurrogate() && all.at(end).isLowSurrogate())
            ++end;
        m_anchor = end;
    }
    removeSelectedText();
}

/*!
    Removes the selected text, or the character before the cursor if nothing is selected.
*/
void QTextCursor::deletePreviousChar() {
    if (isNull())
        return;
    if (!hasSelection()) {
        if (m_position <= 0)
            return;
        if (m_document && isTableBoundary(QTextDocumentPrivate::get(m_document), m_position - 1))
            return;
        int start = m_position - 1;
        const QString all = text();
        if (start > 0 && all.at(start).isLowSurrogate() && all.at(start - 1).isHighSurrogate())
            --start;
        m_anchor = start;
    }
    removeSelectedText();
}

/*!
    Starts a group of changes that undo undoes as one, until the matching endEditBlock(). The groups can be nested.

    \code
    cursor.beginEditBlock();
    cursor.insertText("Total: ");
    cursor.insertText(QString::number(total), bold);
    cursor.endEditBlock(); // one step of undo
    \endcode
*/
void QTextCursor::beginEditBlock() {
    if (QtPrivate::TextCursorEditor *edit = editor())
        edit->beginEditBlock();
    else if (m_document)
        QTextDocumentPrivate::get(m_document)->beginEditBlock(false, this);
}

/*!
    Starts a group of changes like beginEditBlock(), whose changes go into the step of undo of the change before.
*/
void QTextCursor::joinPreviousEditBlock() {
    if (QtPrivate::TextCursorEditor *edit = editor())
        edit->beginEditBlock();
    else if (m_document)
        QTextDocumentPrivate::get(m_document)->beginEditBlock(true, this);
}

/*!
    Ends the group of changes that beginEditBlock() or joinPreviousEditBlock() started.

    \sa beginEditBlock()
*/
void QTextCursor::endEditBlock() {
    if (QtPrivate::TextCursorEditor *edit = editor())
        edit->endEditBlock();
    else if (m_document)
        QTextDocumentPrivate::get(m_document)->endEditBlock();
}

/*!
    Returns the document of the cursor, or \c nullptr for a cursor of a QPlainTextEdit.
*/
QTextDocument *QTextCursor::document() const { return m_document; }

/*!
    Returns \c true if this cursor is a copy of \a other, or \a other of it, and neither has moved since.
*/
bool QTextCursor::isCopyOf(const QTextCursor &other) const {
    return !isNull() && m_copyId == other.m_copyId && *this == other;
}

/*!
    \fn bool QTextCursor::operator==(const QTextCursor &other) const

    Returns \c true if this cursor and \a other are in the same document or editor, at the same position and with the
    same anchor.
*/

/*!
    \fn bool QTextCursor::operator!=(const QTextCursor &other) const

    Returns \c true if this cursor and \a other are not equal.
*/

/*!
    \fn bool QTextCursor::operator<(const QTextCursor &other) const

    Returns \c true if this cursor is before \a other.
*/

/*!
    \fn bool QTextCursor::operator<=(const QTextCursor &other) const

    Returns \c true if this cursor is before \a other or at the same position.
*/

/*!
    \fn bool QTextCursor::operator>(const QTextCursor &other) const

    Returns \c true if this cursor is after \a other.
*/

/*!
    \fn bool QTextCursor::operator>=(const QTextCursor &other) const

    Returns \c true if this cursor is after \a other or at the same position.
*/
