// MIT License - see LICENSE
//
// Editing a QTextDocument: the changes that QTextCursor, QTextList and QTextTable make, the cursors that follow
// them, undo and redo, and find().
#include <QtCore/qregularexpression.h>
#include <QtGui/qtextcursor.h>
#include <QtGui/qtextdocument.h>

#include "qtextcursor_p.h"
#include "qtextdocument_p.h"

#include <algorithm>

using Block = QtPrivate::TextBlockData;
using TableInfo = QtPrivate::TextTableData;

Block QtPrivate::cutBlock(const Block &b, int start, int end) {
    Block part;
    part.format = b.format;
    part.listStyle = b.listStyle;
    part.listNumber = b.listNumber;
    part.listLevel = b.listLevel;
    part.table = b.table;
    part.charFormat = b.charFormat;
    part.rule = b.rule && start == 0;
    part.text = b.text.mid(start, end - start);
    for (QTextLayout::FormatRange range : b.formats) {
        const int s0 = std::max(range.start, start), e0 = std::min(range.start + range.length, end);
        if (e0 <= s0)
            continue;
        range.start = s0 - start;
        range.length = e0 - s0;
        part.formats.append(range);
    }
    return part;
}

namespace {

// Adds the text of `more`, with its formats, to the end of `target`.
void appendBlock(Block &target, const Block &more) {
    const int shift = static_cast<int>(target.text.size());
    target.text += more.text;
    for (QTextLayout::FormatRange range : more.formats) {
        range.start += shift;
        target.formats.append(range);
    }
}

// Inserts `text` at `offset` of `b`: the formats after it move, and one around it takes it in.
void insertInBlock(Block &b, int offset, const QString &text) {
    const int n = static_cast<int>(text.size());
    b.text.insert(offset, text);
    for (QTextLayout::FormatRange &range : b.formats) {
        if (range.start >= offset)
            range.start += n;
        else if (range.start + range.length > offset)
            range.length += n;
    }
}

// Removes the characters from `start` to `end` of `b`, with their formats.
void removeFromBlock(Block &b, int start, int end) {
    const int n = end - start;
    if (n <= 0)
        return;
    b.text.remove(start, n);
    QList<QTextLayout::FormatRange> kept;
    for (QTextLayout::FormatRange range : b.formats) {
        const int s0 = range.start, e0 = range.start + range.length;
        const int s1 = s0 >= end ? s0 - n : std::min(s0, start);
        const int e1 = e0 >= end ? e0 - n : std::min(e0, start);
        if (e1 <= s1)
            continue;
        range.start = s1;
        range.length = e1 - s1;
        kept.append(range);
    }
    b.formats = kept;
}

} // namespace

// ---------------------------------------------------------------------------------------------------------
// The structure of the contents.

QTextDocumentPrivate::~QTextDocumentPrivate() {
    // The cursors of the document become null.
    for (QTextCursor *cursor : cursors) {
        cursor->m_attached = false;
        cursor->m_document = nullptr;
    }
}

void QTextDocumentPrivate::setBlocks(std::vector<Block> &&fresh) {
    const int removed = characters();
    blocks = std::move(fresh);
    if (blocks.empty())
        blocks.emplace_back(); // a document always has a block
    tables = std::move(parsedTables);
    parsedTables.clear();
    rebuildLists();
    rebuildFrames();
    laidOut = false;
    clearUndo();
    // New contents: the document stays as modified as it was.
    const bool clean = revision == cleanRevision;
    revision = nextRevision++;
    if (clean)
        cleanRevision = revision;
    const int last = characters() - 1;
    for (QTextCursor *cursor : cursors) {
        cursor->m_position = std::min(cursor->m_position, last);
        cursor->m_anchor = std::min(cursor->m_anchor, last);
    }
    // The whole text is taken as changed.
    emit q->contentsChange(0, removed, characters());
    emit q->contentsChanged();
}

void QTextDocumentPrivate::rebuildLists() {
    lists.clear();
    std::vector<int> open(17, -1); // the list that is open at each level
    for (std::size_t i = 0; i < blocks.size(); ++i) {
        const Block &b = blocks[i];
        if (b.listStyle == 0) {
            std::fill(open.begin(), open.end(), -1);
            continue;
        }
        const int level = std::clamp(b.listLevel, 1, 16);
        for (int l = level + 1; l < 17; ++l)
            open[static_cast<std::size_t>(l)] = -1;
        int &list = open[static_cast<std::size_t>(level)];
        if (list < 0 || lists[static_cast<std::size_t>(list)].style != b.listStyle) {
            list = static_cast<int>(lists.size());
            lists.push_back({{}, b.listStyle, level});
        }
        lists[static_cast<std::size_t>(list)].blocks.push_back(static_cast<int>(i));
    }
    // The items are numbered on from the number of the first one.
    for (const QtPrivate::TextListData &list : lists) {
        const int start = std::max(1, blocks[static_cast<std::size_t>(list.blocks.front())].listNumber);
        for (std::size_t k = 0; k < list.blocks.size(); ++k)
            blocks[static_cast<std::size_t>(list.blocks[k])].listNumber = start + static_cast<int>(k);
    }
}

void QTextDocumentPrivate::rebuildFrames() {
    while (tableObjects.size() > tables.size()) {
        delete tableObjects.back();
        tableObjects.pop_back();
    }
    for (std::size_t i = 0; i < tables.size(); ++i) {
        if (i == tableObjects.size()) {
            auto *table = new QTextTable(q);
            table->setParent(rootFrame());
            tableObjects.push_back(table);
        }
        const TableInfo &info = tables[i];
        QTextTable *table = tableObjects[i];
        table->m_rows = info.rows;
        table->m_columns = info.columns;
        table->m_firstBlock = info.first;
        table->m_lastBlock = info.last;
        table->m_format = info.format;
    }
    while (listObjects.size() > lists.size()) {
        delete listObjects.back();
        listObjects.pop_back();
    }
    for (std::size_t i = 0; i < lists.size(); ++i) {
        if (i == listObjects.size())
            listObjects.push_back(new QTextList(q));
        QTextListFormat format;
        format.setStyle(static_cast<QTextListFormat::Style>(lists[i].style));
        format.setIndent(lists[i].level);
        listObjects[i]->m_index = static_cast<int>(i);
        listObjects[i]->m_format = format;
    }
}

void QTextDocumentPrivate::tableFormatChanged(const QTextTable *table) {
    const auto it = std::find(tableObjects.begin(), tableObjects.end(), table);
    if (it == tableObjects.end())
        return;
    tables[static_cast<std::size_t>(it - tableObjects.begin())].format = table->format();
    laidOut = false;
    emit q->contentsChanged();
}

void QTextDocumentPrivate::listFormatChanged(const QTextList *list) {
    const auto it = std::find(listObjects.begin(), listObjects.end(), list);
    if (it == listObjects.end())
        return;
    const QtPrivate::TextListData data = lists[static_cast<std::size_t>(it - listObjects.begin())];
    const QTextListFormat format = list->format();
    beginChange(nullptr);
    for (const int b : data.blocks) {
        blocks[static_cast<std::size_t>(b)].listStyle = format.style();
        blocks[static_cast<std::size_t>(b)].listLevel = format.indent() > 0 ? format.indent() : 1;
    }
    const int from = blockPosition(static_cast<std::size_t>(data.blocks.front()));
    const int to = blockPosition(static_cast<std::size_t>(data.blocks.back())) +
                   static_cast<int>(blocks[static_cast<std::size_t>(data.blocks.back())].text.size());
    endChange(from, to - from, to - from, nullptr, -1, false);
}

void QTextDocumentPrivate::renumberTables() {
    std::vector<int> renumber(tables.size(), -1);
    std::vector<TableInfo> kept;
    for (std::size_t i = 0; i < blocks.size(); ++i) {
        const int t = blocks[i].table;
        if (t < 0 || t >= static_cast<int>(tables.size())) {
            blocks[i].table = -1;
            continue;
        }
        int &n = renumber[static_cast<std::size_t>(t)];
        if (n < 0) {
            n = static_cast<int>(kept.size());
            kept.push_back(tables[static_cast<std::size_t>(t)]);
            kept.back().first = static_cast<int>(i);
            kept.back().rows = 0;
        }
        TableInfo &info = kept[static_cast<std::size_t>(n)];
        info.last = static_cast<int>(i);
        ++info.rows;
        blocks[i].table = n;
    }
    tables = std::move(kept);
}

void QTextDocumentPrivate::locate(int pos, std::size_t *block, int *offset) const {
    int start = 0;
    for (std::size_t i = 0; i < blocks.size(); ++i) {
        const int length = static_cast<int>(blocks[i].text.size());
        if (pos <= start + length || i + 1 == blocks.size()) {
            *block = i;
            *offset = std::clamp(pos - start, 0, length);
            return;
        }
        start += length + 1;
    }
    *block = 0;
    *offset = 0;
}

int QTextDocumentPrivate::blockPosition(std::size_t index) const {
    int pos = 0;
    for (std::size_t i = 0; i < index && i < blocks.size(); ++i)
        pos += static_cast<int>(blocks[i].text.size()) + 1;
    return pos;
}

std::vector<int> QTextDocumentPrivate::cellStarts(const Block &block) {
    std::vector<int> starts{0};
    for (int i = 0; i < static_cast<int>(block.text.size()); ++i)
        if (block.text.at(i) == QChar('\t'))
            starts.push_back(i + 1);
    starts.push_back(static_cast<int>(block.text.size()) + 1);
    return starts;
}

// ---------------------------------------------------------------------------------------------------------
// Copying and replacing text.

QtPrivate::TextFragmentData QTextDocumentPrivate::copyRange(int from, int to) const {
    if (from > to)
        std::swap(from, to);
    QtPrivate::TextFragmentData out;
    std::size_t first = 0, last = 0;
    int firstOffset = 0, lastOffset = 0;
    locate(std::max(0, from), &first, &firstOffset);
    locate(std::max(0, to), &last, &lastOffset);
    std::vector<int> renumber(tables.size(), -1);
    for (std::size_t i = first; i <= last; ++i) {
        const Block &b = blocks[i];
        const int s = i == first ? firstOffset : 0;
        const int e = i == last ? lastOffset : static_cast<int>(b.text.size());
        Block part = QtPrivate::cutBlock(b, s, e);
        part.userState = -1;
        // A part of one row is text of a cell, not a row of a table.
        if (part.table >= 0 && first == last)
            part.table = -1;
        if (part.table >= 0) {
            int &n = renumber[static_cast<std::size_t>(part.table)];
            if (n < 0) {
                n = static_cast<int>(out.tables.size());
                out.tables.push_back(tables[static_cast<std::size_t>(part.table)]);
                out.tables.back().rows = 0;
            }
            ++out.tables[static_cast<std::size_t>(n)].rows;
            part.table = n;
        }
        out.blocks.push_back(std::move(part));
    }
    return out;
}

QtPrivate::TextFragmentData QTextDocumentPrivate::contents() const {
    QtPrivate::TextFragmentData out;
    for (const Block &b : blocks)
        out.blocks.push_back(b.copy());
    out.tables = tables;
    return out;
}

int QTextDocumentPrivate::replaceWithFragment(int from, int to, QtPrivate::TextFragmentData &&fragment,
                                              const QTextCursor *cursor, bool typing) {
    if (from > to)
        std::swap(from, to);
    const int last = characters() - 1;
    from = std::clamp(from, 0, last);
    to = std::clamp(to, 0, last);
    beginChange(cursor, typing ? from : -1);
    std::vector<Block> &pieces = fragment.blocks;
    for (Block &b : pieces)
        if (b.table >= 0)
            b.table += static_cast<int>(tables.size());
    std::size_t first = 0, lastBlock = 0;
    int firstOffset = 0, lastOffset = 0;
    locate(from, &first, &firstOffset);
    locate(to, &lastBlock, &lastOffset);
    Block left = QtPrivate::cutBlock(blocks[first], 0, firstOffset);
    const Block right =
        QtPrivate::cutBlock(blocks[lastBlock], lastOffset, static_cast<int>(blocks[lastBlock].text.size()));
    const int cellTable = blocks[first].table;
    std::vector<Block> middle;
    if (pieces.empty()) {
        appendBlock(left, right);
        middle.push_back(std::move(left));
    } else {
        // The first piece goes on in the block where the range starts; one that starts an empty block brings its
        // own paragraph format. Text put into a cell of a table stays in its row.
        const bool startsEmpty = left.text.isEmpty() && !left.rule;
        Block head = startsEmpty ? QtPrivate::cutBlock(pieces.front(), 0, 0) : std::move(left);
        if (startsEmpty && cellTable >= 0)
            head.table = cellTable;
        appendBlock(head, pieces.front());
        middle.push_back(std::move(head));
        for (std::size_t i = 1; i < pieces.size(); ++i)
            middle.push_back(std::move(pieces[i]));
        appendBlock(middle.back(), right);
    }
    int end = 0; // the position after the fragment
    for (std::size_t i = 0; i < first; ++i)
        end += static_cast<int>(blocks[i].text.size()) + 1;
    for (std::size_t i = 0; i + 1 < middle.size(); ++i)
        end += static_cast<int>(middle[i].text.size()) + 1;
    end += static_cast<int>(middle.back().text.size() - right.text.size());
    std::vector<Block> fresh;
    fresh.reserve(blocks.size() - (lastBlock - first + 1) + middle.size());
    for (std::size_t i = 0; i < first; ++i)
        fresh.push_back(std::move(blocks[i]));
    for (Block &b : middle)
        fresh.push_back(std::move(b));
    for (std::size_t i = lastBlock + 1; i < blocks.size(); ++i)
        fresh.push_back(std::move(blocks[i]));
    blocks = std::move(fresh);
    tables.insert(tables.end(), fragment.tables.begin(), fragment.tables.end());
    renumberTables();
    endChange(from, to - from, end - from, cursor, typing ? end : -1);
    return end;
}

// ---------------------------------------------------------------------------------------------------------
// Formats.

void QTextDocumentPrivate::applyCharFormat(int from, int to, const QTextCharFormat &format, bool merge,
                                           const QTextCursor *cursor) {
    if (from > to)
        std::swap(from, to);
    if (from == to)
        return;
    beginChange(cursor);
    std::size_t first = 0, last = 0;
    int firstOffset = 0, lastOffset = 0;
    locate(from, &first, &firstOffset);
    locate(to, &last, &lastOffset);
    for (std::size_t i = first; i <= last; ++i) {
        Block &b = blocks[i];
        const int n = static_cast<int>(b.text.size());
        const int s = i == first ? firstOffset : 0;
        const int e = i == last ? lastOffset : n;
        if (s >= e)
            continue;
        // The text in pieces of one format each, the ones in the range changed.
        std::vector<int> cuts{0, n, s, e};
        for (const QTextLayout::FormatRange &range : b.formats) {
            cuts.push_back(std::clamp(range.start, 0, n));
            cuts.push_back(std::clamp(range.start + range.length, 0, n));
        }
        std::sort(cuts.begin(), cuts.end());
        cuts.erase(std::unique(cuts.begin(), cuts.end()), cuts.end());
        QList<QTextLayout::FormatRange> fresh;
        for (std::size_t k = 0; k + 1 < cuts.size(); ++k) {
            const int c0 = cuts[k], c1 = cuts[k + 1];
            if (c1 <= c0)
                continue;
            QTextCharFormat piece = formatAt(b, c0);
            if (c0 >= s && c1 <= e) {
                // An image keeps what makes it one.
                if (merge || piece.isImageFormat())
                    piece.merge(format);
                else
                    piece = format;
            }
            if (piece.isEmpty())
                continue;
            if (!fresh.isEmpty() && fresh.last().start + fresh.last().length == c0 && fresh.last().format == piece)
                fresh.last().length += c1 - c0;
            else
                fresh.append({c0, c1 - c0, piece});
        }
        b.formats = fresh;
    }
    endChange(from, to - from, to - from, cursor, -1, false);
}

void QTextDocumentPrivate::applyBlockFormat(std::size_t first, std::size_t last, const QTextBlockFormat &format,
                                            bool merge, const QTextCursor *cursor) {
    beginChange(cursor);
    for (std::size_t i = first; i <= last && i < blocks.size(); ++i) {
        if (merge)
            blocks[i].format.merge(format);
        else
            blocks[i].format = format;
    }
    const int from = blockPosition(first);
    const int to = blockPosition(last) + static_cast<int>(blocks[last].text.size());
    endChange(from, to - from, to - from, cursor, -1, false);
}

void QTextDocumentPrivate::applyBlockCharFormat(std::size_t first, std::size_t last, const QTextCharFormat &format,
                                                bool merge, const QTextCursor *cursor) {
    beginChange(cursor);
    for (std::size_t i = first; i <= last && i < blocks.size(); ++i) {
        if (merge)
            blocks[i].charFormat.merge(format);
        else
            blocks[i].charFormat = format;
    }
    const int from = blockPosition(first);
    const int to = blockPosition(last) + static_cast<int>(blocks[last].text.size());
    endChange(from, to - from, to - from, cursor, -1, false);
}

void QTextDocumentPrivate::applyListFormat(std::size_t first, std::size_t last, const QTextListFormat &format,
                                           const QTextCursor *cursor) {
    beginChange(cursor);
    for (std::size_t i = first; i <= last && i < blocks.size(); ++i) {
        Block &b = blocks[i];
        if (format.style() == QTextListFormat::ListStyleUndefined) {
            b.listStyle = 0;
            b.listLevel = 0;
        } else {
            b.listStyle = format.style();
            b.listLevel = format.indent() > 0 ? format.indent() : 1;
        }
        b.listNumber = 0;
    }
    const int from = blockPosition(first);
    const int to = blockPosition(last) + static_cast<int>(blocks[last].text.size());
    endChange(from, to - from, to - from, cursor, -1, false);
}

// ---------------------------------------------------------------------------------------------------------
// Changes, cursors and undo.

QtPrivate::TextDocumentState QTextDocumentPrivate::state(int position, int anchor) const {
    QtPrivate::TextDocumentState s;
    s.contents = contents();
    s.position = position;
    s.anchor = anchor;
    s.after = position;
    s.revision = revision;
    return s;
}

void QTextDocumentPrivate::beginChange(const QTextCursor *cursor, int typingAt) {
    m_pushed = false;
    if (!undoRedoEnabled) {
        typingEnd = -1;
        return;
    }
    if (editBlockDepth > 0) {
        if (!editBlockRecorded) {
            undoStack.push_back(state(cursor ? cursor->position() : 0, cursor ? cursor->anchor() : 0));
            redoStack.clear();
            editBlockRecorded = true;
            m_pushed = true;
        }
        return;
    }
    // Typing goes on in the step of the typing before it.
    if (typingAt >= 0 && typingAt == typingEnd && !undoStack.empty() && redoStack.empty())
        return;
    undoStack.push_back(state(cursor ? cursor->position() : 0, cursor ? cursor->anchor() : 0));
    redoStack.clear();
    m_pushed = true;
}

void QTextDocumentPrivate::endChange(int from, int removed, int added, const QTextCursor *cursor, int typedEnd,
                                     bool textChanged) {
    Q_UNUSED(cursor);
    revision = nextRevision++;
    if (undoRedoEnabled && !undoStack.empty())
        undoStack.back().after = from + added;
    if (editBlockDepth == 0)
        typingEnd = typedEnd;
    if (textChanged)
        for (QTextCursor *c : cursors)
            c->adjust(from, removed, added);
    rebuildLists();
    rebuildFrames();
    laidOut = false;
    emit q->contentsChange(from, removed, added);
    emit q->contentsChanged();
    updateModified();
    undoSignals();
    if (m_pushed)
        emit q->undoCommandAdded();
    m_pushed = false;
}

void QTextDocumentPrivate::adjustCursors(int from, int removed, int added) {
    for (QTextCursor *c : cursors)
        c->adjust(from, removed, added);
}

void QTextDocumentPrivate::updateModified() {
    const bool modified = revision != cleanRevision;
    if (q->m_modified == modified)
        return;
    q->m_modified = modified;
    emit q->modificationChanged(modified);
}

void QTextDocumentPrivate::undoSignals() {
    const bool hasUndo = !undoStack.empty(), hasRedo = !redoStack.empty();
    if (hasUndo != m_hadUndo) {
        m_hadUndo = hasUndo;
        emit q->undoAvailable(hasUndo);
    }
    if (hasRedo != m_hadRedo) {
        m_hadRedo = hasRedo;
        emit q->redoAvailable(hasRedo);
    }
}

void QTextDocumentPrivate::restore(QtPrivate::TextDocumentState &&s) {
    const int removed = characters();
    blocks = std::move(s.contents.blocks);
    if (blocks.empty())
        blocks.emplace_back();
    tables = std::move(s.contents.tables);
    revision = s.revision;
    rebuildLists();
    rebuildFrames();
    laidOut = false;
    const int last = characters() - 1;
    for (QTextCursor *cursor : cursors) {
        cursor->m_position = std::min(cursor->m_position, last);
        cursor->m_anchor = std::min(cursor->m_anchor, last);
    }
    emit q->contentsChange(0, removed, characters());
    emit q->contentsChanged();
    updateModified();
}

bool QTextDocumentPrivate::undoRedo(bool undo, QTextCursor *cursor) {
    std::vector<QtPrivate::TextDocumentState> &from = undo ? undoStack : redoStack;
    std::vector<QtPrivate::TextDocumentState> &to = undo ? redoStack : undoStack;
    if (from.empty() || editBlockDepth > 0)
        return false;
    QtPrivate::TextDocumentState target = std::move(from.back());
    from.pop_back();
    QtPrivate::TextDocumentState now = state(target.position, target.anchor);
    now.after = target.after;
    to.push_back(std::move(now));
    const int position = target.position, anchor = target.anchor, after = target.after;
    typingEnd = -1;
    restore(std::move(target));
    if (cursor && !cursor->isNull()) {
        if (undo) {
            cursor->setPosition(anchor);
            cursor->setPosition(position, QTextCursor::KeepAnchor);
        } else {
            cursor->setPosition(after);
        }
    }
    undoSignals();
    return true;
}

void QTextDocumentPrivate::beginEditBlock(bool join, const QTextCursor *cursor) {
    Q_UNUSED(cursor);
    if (editBlockDepth++ == 0) {
        // Joining the step before: the changes go into it, as long as there is one.
        editBlockRecorded = join && undoRedoEnabled && !undoStack.empty() && redoStack.empty();
        typingEnd = -1;
    }
}

void QTextDocumentPrivate::endEditBlock() {
    if (editBlockDepth == 0)
        return;
    --editBlockDepth;
    if (editBlockDepth == 0)
        editBlockRecorded = false;
}

void QTextDocumentPrivate::clearUndo() {
    undoStack.clear();
    redoStack.clear();
    typingEnd = -1;
    undoSignals();
}

namespace QtPrivate {

TextCursorEditor::~TextCursorEditor() = default;

void setCursorEditor(QTextDocument *document, TextCursorEditor *editor) {
    if (document)
        QTextDocumentPrivate::get(document)->cursorEditor = editor;
}

} // namespace QtPrivate

// ---------------------------------------------------------------------------------------------------------
// The API of QTextDocument for editing.

/*!
    \since 6.0

    Returns the list that the block is an item of, or \c nullptr.

    \sa QTextCursor::createList()
*/
QTextList *QTextBlock::textList() const {
    const QTextDocumentPrivate *d = m_document ? QTextDocumentPrivate::get(m_document) : nullptr;
    if (!d)
        return nullptr;
    for (std::size_t i = 0; i < d->lists.size(); ++i) {
        const std::vector<int> &items = d->lists[i].blocks;
        if (std::find(items.begin(), items.end(), m_index) != items.end())
            return i < d->listObjects.size() ? d->listObjects[i] : nullptr;
    }
    return nullptr;
}

/*!
    \since 6.0

    Returns a new document with the contents of this one: its text and formats, its default font, text option,
    margin and style sheet, its meta information and its resources. \a parent is the parent of the new document.
    The undo history is not copied.
*/
QTextDocument *QTextDocument::clone(QObject *parent) const {
    auto *copy = new QTextDocument(parent);
    QTextDocumentPrivate *c = copy->d.get();
    c->font = d->font;
    c->option = d->option;
    c->title = d->title;
    c->url = d->url;
    c->textWidth = d->textWidth;
    c->margin = d->margin;
    c->styleSheet = d->styleSheet;
    c->styleRules = d->styleRules;
    c->resources = d->resources;
    c->cachedResources = d->cachedResources;
    c->baseUrl = d->baseUrl;
    QtPrivate::TextFragmentData all = d->contents();
    c->parsedTables = std::move(all.tables);
    c->setBlocks(std::move(all.blocks));
    return copy;
}

/*!
    \since 6.0

    Returns the text of the document as it is held: U+2029, the paragraph separator, between the blocks, U+2028 for
    a line break inside one, and a tab between the cells of a row of a table.

    \sa toPlainText()
*/
QString QTextDocument::toRawText() const {
    QString text;
    for (std::size_t i = 0; i < d->blocks.size(); ++i) {
        if (i > 0)
            text.append(QChar(0x2029));
        text.append(d->blocks[i].text);
    }
    return text;
}

namespace {

bool isWordCharacter(QChar c) { return c.isLetterOrNumber() || c == QChar('_'); }

bool isWholeWord(const QString &text, qsizetype start, qsizetype length) {
    if (start > 0 && isWordCharacter(text.at(start - 1)))
        return false;
    const qsizetype end = start + length;
    return end >= text.size() || !isWordCharacter(text.at(end));
}

} // namespace

/*!
    \since 6.0

    Finds the next occurrence of \a subString in the document, from the position \a from, and returns a cursor that
    selects it; returns a null cursor if there is none. \a options say how to look: FindBackward looks for the last
    occurrence that ends at \a from at the latest, FindCaseSensitively matches the case of the letters, and
    FindWholeWords matches whole words only. An occurrence is in one block.

    \code
    for (QTextCursor found = document.find("Kestrel"); !found.isNull(); found = document.find("Kestrel", found))
        found.mergeCharFormat(highlight);
    \endcode
*/
QTextCursor QTextDocument::find(const QString &subString, int from, FindFlags options) const {
    if (subString.isEmpty())
        return QTextCursor();
    const Qt::CaseSensitivity cs = options.testFlag(FindCaseSensitively) ? Qt::CaseSensitive : Qt::CaseInsensitive;
    const bool backward = options.testFlag(FindBackward);
    const qsizetype length = subString.size();
    const int count = static_cast<int>(d->blocks.size());
    std::size_t at = 0;
    int offset = 0;
    d->locate(std::max(0, from), &at, &offset);
    int i = static_cast<int>(at);
    while (i >= 0 && i < count) {
        const QString &text = d->blocks[static_cast<std::size_t>(i)].text;
        const int base = d->blockPosition(static_cast<std::size_t>(i));
        qsizetype found = -1;
        if (!backward) {
            for (qsizetype p = text.indexOf(subString, i == static_cast<int>(at) ? offset : 0, cs); p >= 0;
                 p = text.indexOf(subString, p + 1, cs)) {
                if (!options.testFlag(FindWholeWords) || isWholeWord(text, p, length)) {
                    found = p;
                    break;
                }
            }
        } else {
            const qsizetype limit = i == static_cast<int>(at) ? offset : text.size();
            for (qsizetype p = limit - length; p >= 0; --p) {
                if (QStringView(text).mid(p, length).compare(subString, cs) == 0 &&
                    (!options.testFlag(FindWholeWords) || isWholeWord(text, p, length))) {
                    found = p;
                    break;
                }
            }
        }
        if (found >= 0) {
            QTextCursor cursor(const_cast<QTextDocument *>(this));
            cursor.setPosition(base + static_cast<int>(found));
            cursor.setPosition(base + static_cast<int>(found + length), QTextCursor::KeepAnchor);
            return cursor;
        }
        i += backward ? -1 : 1;
    }
    return QTextCursor();
}

/*!
    \since 6.0
    \overload

    Finds the next occurrence of \a subString after the selection of \a cursor, or before it with FindBackward in
    \a options. A null \a cursor looks from the start, or from the end backward.
*/
QTextCursor QTextDocument::find(const QString &subString, const QTextCursor &cursor, FindFlags options) const {
    int from = 0;
    if (!cursor.isNull())
        from = options.testFlag(FindBackward) ? cursor.selectionStart() : cursor.selectionEnd();
    else if (options.testFlag(FindBackward))
        from = characterCount() - 1;
    return find(subString, from, options);
}

/*!
    \since 6.0
    \overload

    Finds the next match of the regular expression \a expr from the position \a from. The case of the letters
    follows the options of \a expr: FindCaseSensitively in \a options is ignored. A match is in one block, and is
    not empty.
*/
QTextCursor QTextDocument::find(const QRegularExpression &expr, int from, FindFlags options) const {
    if (!expr.isValid())
        return QTextCursor();
    const bool backward = options.testFlag(FindBackward);
    const int count = static_cast<int>(d->blocks.size());
    std::size_t at = 0;
    int offset = 0;
    d->locate(std::max(0, from), &at, &offset);
    int i = static_cast<int>(at);
    while (i >= 0 && i < count) {
        const QString &text = d->blocks[static_cast<std::size_t>(i)].text;
        const int base = d->blockPosition(static_cast<std::size_t>(i));
        const bool here = i == static_cast<int>(at);
        qsizetype start = -1, length = 0;
        QRegularExpressionMatchIterator it = expr.globalMatch(text, !backward && here ? offset : 0);
        while (it.hasNext()) {
            const QRegularExpressionMatch match = it.next();
            const qsizetype s = match.capturedStart(), n = match.capturedLength();
            if (n <= 0)
                continue;
            if (options.testFlag(FindWholeWords) && !isWholeWord(text, s, n))
                continue;
            if (backward) {
                if (here && s + n > offset)
                    break;
                start = s;
                length = n;
            } else {
                start = s;
                length = n;
                break;
            }
        }
        if (start >= 0) {
            QTextCursor cursor(const_cast<QTextDocument *>(this));
            cursor.setPosition(base + static_cast<int>(start));
            cursor.setPosition(base + static_cast<int>(start + length), QTextCursor::KeepAnchor);
            return cursor;
        }
        i += backward ? -1 : 1;
    }
    return QTextCursor();
}

/*!
    \since 6.0
    \overload

    Finds the next match of \a expr after the selection of \a cursor, or before it with FindBackward in \a options.
*/
QTextCursor QTextDocument::find(const QRegularExpression &expr, const QTextCursor &cursor, FindFlags options) const {
    int from = 0;
    if (!cursor.isNull())
        from = options.testFlag(FindBackward) ? cursor.selectionStart() : cursor.selectionEnd();
    else if (options.testFlag(FindBackward))
        from = characterCount() - 1;
    return find(expr, from, options);
}

/*!
    \since 6.0

    Turns undo and redo on, if \a enable is \c true, or off; turning them off clears the history. They are on in
    a new document.

    \sa isUndoRedoEnabled()
*/
void QTextDocument::setUndoRedoEnabled(bool enable) {
    if (d->undoRedoEnabled == enable)
        return;
    d->undoRedoEnabled = enable;
    if (!enable)
        d->clearUndo();
}

/*!
    \since 6.0

    Returns \c true if the changes of the document can be undone.

    \sa setUndoRedoEnabled()
*/
bool QTextDocument::isUndoRedoEnabled() const { return d->undoRedoEnabled; }

/*!
    \since 6.0

    Returns \c true if there is a change to undo.
*/
bool QTextDocument::isUndoAvailable() const { return !d->undoStack.empty(); }

/*!
    \since 6.0

    Returns \c true if there is an undone change to do again.
*/
bool QTextDocument::isRedoAvailable() const { return !d->redoStack.empty(); }

/*!
    \since 6.0

    Returns the number of steps that undo() can go back.
*/
int QTextDocument::availableUndoSteps() const { return static_cast<int>(d->undoStack.size()); }

/*!
    \since 6.0

    Returns the number of steps that redo() can go forward.
*/
int QTextDocument::availableRedoSteps() const { return static_cast<int>(d->redoStack.size()); }

/*!
    \since 6.0

    Clears the undo history, and the redo history.
*/
void QTextDocument::clearUndoRedoStacks() { d->clearUndo(); }

/*!
    \since 6.0

    Undoes the last change, or the last group of changes between QTextCursor::beginEditBlock() and
    QTextCursor::endEditBlock(), and puts \a cursor, if it is not null, where the change was. Text typed through a
    cursor, one insertText() after the other, is undone as one step.

    \code
    QTextCursor cursor(&document);
    cursor.insertText("Hello");
    document.undo(&cursor); // the document is empty again
    \endcode

    \sa redo(), isUndoAvailable()
*/
void QTextDocument::undo(QTextCursor *cursor) { d->undoRedo(true, cursor); }

/*!
    \since 6.0

    Does the last undone change again, and puts \a cursor, if it is not null, after it.

    \sa undo(), isRedoAvailable()
*/
void QTextDocument::redo(QTextCursor *cursor) { d->undoRedo(false, cursor); }

/*!
    \since 6.0
    \overload

    Undoes the last change.
*/
void QTextDocument::undo() { d->undoRedo(true, nullptr); }

/*!
    \since 6.0
    \overload

    Does the last undone change again.
*/
void QTextDocument::redo() { d->undoRedo(false, nullptr); }

// ---------------------------------------------------------------------------------------------------------
// QTextList.

/*!
    \class QTextList
    \inmodule QtGui
    \since 6.0
    \brief The QTextList class is a list of a QTextDocument: paragraphs that are its items, marked with bullets or
    numbers.

    A list comes from the HTML or Markdown of the document, or from QTextCursor::createList() and
    QTextCursor::insertList(). Its items are blocks of the document, in order, numbered from 1 or from the number of
    the first one; QTextBlock::textList() returns the list of a block.

    \code
    QTextCursor cursor(&document);
    QTextList *list = cursor.insertList(QTextListFormat::ListDecimal);
    cursor.insertText("Plug it in");
    cursor.insertBlock(); // the next item
    cursor.insertText("Switch it on");
    qDebug() << list->count() << list->itemText(list->item(1)); // 2 "2."
    \endcode

    \differences
    A list is worked out from its items: the run of blocks of one style at one level, which ends at a block of
    another style or out of the list. A block added to a list elsewhere in the document starts a list of its own.
    The format of a list is its style and its indent, the level; there is no prefix or suffix of the numbers.
    QTextList derives from QTextObject, and there is no QTextBlockGroup.
    \enddifferences

    \sa QTextListFormat, QTextCursor::createList()
*/

/*!
    Constructs a list of the document \a doc, with no items. The lists of a document are made by the document.
*/
QTextList::QTextList(QTextDocument *doc) : QTextObject(doc) { setFormat(QTextListFormat()); }

/*!
    Destroys the list.
*/
QTextList::~QTextList() = default;

namespace {

const QtPrivate::TextListData *listData(const QTextDocument *document, int index) {
    if (!document)
        return nullptr;
    const QTextDocumentPrivate *d = QTextDocumentPrivate::get(document);
    return index >= 0 && index < static_cast<int>(d->lists.size()) ? &d->lists[static_cast<std::size_t>(index)]
                                                                   : nullptr;
}

QString romanOrLetter(int style, int number) {
    switch (style) {
    case QTextListFormat::ListDecimal:
        return QString::number(number);
    case QTextListFormat::ListLowerAlpha:
        return QString(QChar(static_cast<char16_t>('a' + (number - 1) % 26)));
    case QTextListFormat::ListUpperAlpha:
        return QString(QChar(static_cast<char16_t>('A' + (number - 1) % 26)));
    default:
        return QString();
    }
}

} // namespace

/*!
    Returns the number of items of the list.
*/
int QTextList::count() const {
    const QtPrivate::TextListData *data = listData(document(), m_index);
    return data ? static_cast<int>(data->blocks.size()) : 0;
}

/*!
    Returns item \a i of the list, counted from 0, or an invalid block.
*/
QTextBlock QTextList::item(int i) const {
    const QtPrivate::TextListData *data = listData(document(), m_index);
    if (!data || i < 0 || i >= static_cast<int>(data->blocks.size()))
        return QTextBlock();
    return QTextBlock(document(), data->blocks[static_cast<std::size_t>(i)]);
}

/*!
    Returns the index of the item \a block in the list, from 0, or -1 if it is not an item of the list.
*/
int QTextList::itemNumber(const QTextBlock &block) const {
    const QtPrivate::TextListData *data = listData(document(), m_index);
    if (!data || block.document() != document())
        return -1;
    const auto it = std::find(data->blocks.begin(), data->blocks.end(), block.blockNumber());
    return it == data->blocks.end() ? -1 : static_cast<int>(it - data->blocks.begin());
}

/*!
    Returns the number or letter that marks the item \a block, with its full stop, as "3." or "c."; an empty string
    for a list of bullets or a block that is not an item.
*/
QString QTextList::itemText(const QTextBlock &block) const {
    if (itemNumber(block) < 0)
        return QString();
    const QTextDocumentPrivate *d = QTextDocumentPrivate::get(document());
    const int number = d->blocks[static_cast<std::size_t>(block.blockNumber())].listNumber;
    const QString mark = romanOrLetter(format().style(), number);
    return mark.isEmpty() ? mark : mark + QChar('.');
}

/*!
    Takes item \a i, counted from 0, out of the list. The block stays in the document.
*/
void QTextList::removeItem(int i) { remove(item(i)); }

/*!
    Takes \a block out of the list. The block stays in the document.
*/
void QTextList::remove(const QTextBlock &block) {
    if (itemNumber(block) < 0)
        return;
    const auto index = static_cast<std::size_t>(block.blockNumber());
    QTextDocumentPrivate::get(document())->applyListFormat(index, index, QTextListFormat(), nullptr);
}

/*!
    Makes \a block an item of the list, with its style and level.
*/
void QTextList::add(const QTextBlock &block) {
    if (!block.isValid() || block.document() != document())
        return;
    const auto index = static_cast<std::size_t>(block.blockNumber());
    QTextDocumentPrivate::get(document())->applyListFormat(index, index, format(), nullptr);
}

/*!
    Sets the format of the list to \a format: its style, and its indent, which is the level of its items.

    \code
    QTextListFormat format = list->format();
    format.setStyle(QTextListFormat::ListUpperAlpha);
    list->setFormat(format);
    \endcode
*/
void QTextList::setFormat(const QTextListFormat &format) {
    QTextListFormat kept = format;
    if (kept.indent() <= 0)
        kept.setIndent(1);
    QTextObject::setFormat(kept);
    if (QTextDocument *doc = document(); doc && m_index >= 0)
        QTextDocumentPrivate::get(doc)->listFormatChanged(this);
}

/*!
    \fn QTextListFormat QTextList::format() const

    Returns the format of the list.
*/

// ---------------------------------------------------------------------------------------------------------
// QTextTable and QTextTableCell.

namespace {

// The data of `table`, if it is still a table of its document.
const TableInfo *tableData(const QTextTable *table, const QTextDocumentPrivate **d, std::size_t *index) {
    const QTextDocument *document = table ? table->document() : nullptr;
    if (!document)
        return nullptr;
    *d = QTextDocumentPrivate::get(document);
    const auto it = std::find((*d)->tableObjects.begin(), (*d)->tableObjects.end(), table);
    if (it == (*d)->tableObjects.end())
        return nullptr;
    *index = static_cast<std::size_t>(it - (*d)->tableObjects.begin());
    return &(*d)->tables[*index];
}

} // namespace

/*!
    Returns the cell at \a row and \a column, or an invalid cell if there is none.

    \code
    QTextCursor cursor = table->cellAt(0, 1).firstCursorPosition();
    cursor.insertText("Price");
    \endcode
*/
QTextTableCell QTextTable::cellAt(int row, int column) const {
    if (row < 0 || row >= m_rows || column < 0 || column >= m_columns)
        return QTextTableCell();
    return QTextTableCell(this, row, column);
}

/*!
    \overload

    Returns the cell that the position \a position of the document is in, or an invalid cell.
*/
QTextTableCell QTextTable::cellAt(int position) const {
    const QTextDocumentPrivate *d = nullptr;
    std::size_t index = 0;
    const TableInfo *info = tableData(this, &d, &index);
    if (!info)
        return QTextTableCell();
    std::size_t block = 0;
    int offset = 0;
    d->locate(position, &block, &offset);
    if (d->blocks[block].table != static_cast<int>(index))
        return QTextTableCell();
    const std::vector<int> starts = QTextDocumentPrivate::cellStarts(d->blocks[block]);
    int column = 0;
    while (column + 2 < static_cast<int>(starts.size()) && starts[static_cast<std::size_t>(column) + 1] <= offset)
        ++column;
    return cellAt(static_cast<int>(block) - info->first, std::min(column, m_columns - 1));
}

/*!
    \overload

    Returns the cell that \a cursor is in, or an invalid cell.
*/
QTextTableCell QTextTable::cellAt(const QTextCursor &cursor) const { return cellAt(cursor.position()); }

/*!
    Returns a cursor at the start of the row that \a cursor is in.
*/
QTextCursor QTextTable::rowStart(const QTextCursor &cursor) const {
    const QTextTableCell cell = cellAt(cursor);
    return cell.isValid() ? cellAt(cell.row(), 0).firstCursorPosition() : QTextCursor();
}

/*!
    Returns a cursor at the end of the row that \a cursor is in.
*/
QTextCursor QTextTable::rowEnd(const QTextCursor &cursor) const {
    const QTextTableCell cell = cellAt(cursor);
    return cell.isValid() ? cellAt(cell.row(), m_columns - 1).lastCursorPosition() : QTextCursor();
}

/*!
    Gives the table \a rows rows and \a columns columns, adding empty ones at the end or removing the last ones.
*/
void QTextTable::resize(int rows, int columns) {
    if (rows <= 0 || columns <= 0)
        return;
    if (columns > m_columns)
        insertColumns(m_columns, columns - m_columns);
    else if (columns < m_columns)
        removeColumns(columns, m_columns - columns);
    if (rows > m_rows)
        insertRows(m_rows, rows - m_rows);
    else if (rows < m_rows)
        removeRows(rows, m_rows - rows);
}

/*!
    Inserts \a rows empty rows before the row \a index; at the end if \a index is the number of rows.

    \code
    table->insertRows(table->rows(), 1); // a row at the end, as appendRows(1)
    \endcode
*/
void QTextTable::insertRows(int index, int rows) {
    const QTextDocumentPrivate *cd = nullptr;
    std::size_t t = 0;
    const TableInfo *info = tableData(this, &cd, &t);
    if (!info || rows <= 0 || index < 0 || index > m_rows)
        return;
    auto *d = const_cast<QTextDocumentPrivate *>(cd);
    const auto at = static_cast<std::size_t>(info->first) + static_cast<std::size_t>(index);
    const int columns = info->columns;
    const Block &like = d->blocks[static_cast<std::size_t>(index < m_rows ? info->first + index : info->last)];
    std::vector<Block> fresh;
    for (int r = 0; r < rows; ++r) {
        Block row;
        row.text = QString(columns - 1, QChar('\t'));
        row.format = like.format;
        row.table = static_cast<int>(t);
        fresh.push_back(std::move(row));
    }
    d->beginChange(nullptr);
    const int from = d->blockPosition(at);
    d->blocks.insert(d->blocks.begin() + static_cast<std::ptrdiff_t>(at), std::make_move_iterator(fresh.begin()),
                     std::make_move_iterator(fresh.end()));
    d->renumberTables();
    d->endChange(from, 0, rows * columns, nullptr);
}

/*!
    Inserts \a columns empty columns before the column \a index; at the end if \a index is the number of columns.
*/
void QTextTable::insertColumns(int index, int columns) {
    const QTextDocumentPrivate *cd = nullptr;
    std::size_t t = 0;
    const TableInfo *info = tableData(this, &cd, &t);
    if (!info || columns <= 0 || index < 0 || index > m_columns)
        return;
    auto *d = const_cast<QTextDocumentPrivate *>(cd);
    const int first = info->first, last = info->last;
    d->beginChange(nullptr);
    const int from = d->blockPosition(static_cast<std::size_t>(first));
    int removed = 0, added = 0;
    const QString tabs(columns, QChar('\t'));
    for (int r = first; r <= last; ++r) {
        Block &row = d->blocks[static_cast<std::size_t>(r)];
        removed += static_cast<int>(row.text.size()) + 1;
        const std::vector<int> starts = QTextDocumentPrivate::cellStarts(row);
        const int offset =
            index < m_columns ? starts[static_cast<std::size_t>(index)] : static_cast<int>(row.text.size());
        // A column at the end goes after the last cell: its tab comes before it.
        const int position = d->blockPosition(static_cast<std::size_t>(r)) + offset;
        insertInBlock(row, offset, tabs);
        d->adjustCursors(position, 0, columns);
        added += static_cast<int>(row.text.size()) + 1;
    }
    TableInfo &mutableInfo = d->tables[t];
    mutableInfo.columns += columns;
    mutableInfo.format.setColumns(mutableInfo.columns);
    d->endChange(from, removed, added, nullptr, -1, false);
}

/*!
    Adds \a count empty rows at the end of the table.
*/
void QTextTable::appendRows(int count) { insertRows(m_rows, count); }

/*!
    Adds \a count empty columns at the right of the table.
*/
void QTextTable::appendColumns(int count) { insertColumns(m_columns, count); }

/*!
    Removes \a rows rows from the row \a index, with their text. Removing all the rows removes the table.
*/
void QTextTable::removeRows(int index, int rows) {
    const QTextDocumentPrivate *cd = nullptr;
    std::size_t t = 0;
    const TableInfo *info = tableData(this, &cd, &t);
    if (!info || rows <= 0 || index < 0 || index >= m_rows)
        return;
    auto *d = const_cast<QTextDocumentPrivate *>(cd);
    rows = std::min(rows, m_rows - index);
    const auto first = static_cast<std::size_t>(info->first) + static_cast<std::size_t>(index);
    const std::size_t last = first + static_cast<std::size_t>(rows);
    d->beginChange(nullptr);
    const int from = d->blockPosition(first);
    const int removed = d->blockPosition(last) - from;
    d->blocks.erase(d->blocks.begin() + static_cast<std::ptrdiff_t>(first),
                    d->blocks.begin() + static_cast<std::ptrdiff_t>(last));
    if (d->blocks.empty())
        d->blocks.emplace_back();
    d->renumberTables();
    d->endChange(std::min(from, d->characters() - 1), removed, 0, nullptr);
}

/*!
    Removes \a columns columns from the column \a index, with their text. Removing all the columns removes the
    table.
*/
void QTextTable::removeColumns(int index, int columns) {
    const QTextDocumentPrivate *cd = nullptr;
    std::size_t t = 0;
    const TableInfo *info = tableData(this, &cd, &t);
    if (!info || columns <= 0 || index < 0 || index >= m_columns)
        return;
    columns = std::min(columns, m_columns - index);
    if (columns == m_columns) {
        removeRows(0, m_rows);
        return;
    }
    auto *d = const_cast<QTextDocumentPrivate *>(cd);
    const int first = info->first, last = info->last;
    d->beginChange(nullptr);
    const int from = d->blockPosition(static_cast<std::size_t>(first));
    int removed = 0, added = 0;
    for (int r = first; r <= last; ++r) {
        Block &row = d->blocks[static_cast<std::size_t>(r)];
        removed += static_cast<int>(row.text.size()) + 1;
        const std::vector<int> starts = QTextDocumentPrivate::cellStarts(row);
        // The cells and the tabs after them; the last cells with the tab before them.
        int s = starts[static_cast<std::size_t>(index)];
        int e = starts[static_cast<std::size_t>(index) + static_cast<std::size_t>(columns)];
        if (index + columns >= m_columns) {
            s -= 1;
            e = static_cast<int>(row.text.size());
        }
        const int position = d->blockPosition(static_cast<std::size_t>(r)) + s;
        removeFromBlock(row, s, e);
        d->adjustCursors(position, e - s, 0);
        added += static_cast<int>(row.text.size()) + 1;
    }
    TableInfo &mutableInfo = d->tables[t];
    mutableInfo.columns -= columns;
    mutableInfo.format.setColumns(mutableInfo.columns);
    d->endChange(from, removed, added, nullptr, -1, false);
}

/*!
    \class QTextTableCell
    \inmodule QtGui
    \since 6.0
    \brief The QTextTableCell class is a cell of a QTextTable.

    A cell is a place in its table, a row and a column, and the range of the document between its first and last
    position. A cursor from firstCursorPosition() edits its text:

    \code
    for (int row = 0; row < table->rows(); ++row)
        table->cellAt(row, 0).firstCursorPosition().insertText(QString::number(row + 1));
    \endcode

    \differences
    A cell spans one row and one column, and has no format of its own: format() is that of its text, and
    setFormat() merges a format into its text.
    \enddifferences

    \sa QTextTable::cellAt()
*/

/*!
    \fn QTextTableCell::QTextTableCell()

    Constructs an invalid cell.
*/

/*!
    Returns \c true if this is a cell of a table, and the table still has it.
*/
bool QTextTableCell::isValid() const {
    return m_table && m_row >= 0 && m_column >= 0 && m_row < m_table->rows() && m_column < m_table->columns();
}

/*!
    \fn int QTextTableCell::row() const

    Returns the row of the cell, from 0, or -1 for an invalid cell.
*/

/*!
    \fn int QTextTableCell::column() const

    Returns the column of the cell, from 0, or -1 for an invalid cell.
*/

/*!
    \fn int QTextTableCell::rowSpan() const

    Returns the number of rows that the cell spans, which is 1.
*/

/*!
    \fn int QTextTableCell::columnSpan() const

    Returns the number of columns that the cell spans, which is 1.
*/

/*!
    \fn int QTextTableCell::tableCellFormatIndex() const

    Returns -1: formats are not kept in a list of the document.
*/

/*!
    \fn bool QTextTableCell::operator==(const QTextTableCell &other) const

    Returns \c true if this cell and \a other are the same cell of the same table.
*/

/*!
    \fn bool QTextTableCell::operator!=(const QTextTableCell &other) const

    Returns \c true if this cell and \a other are not the same cell.
*/

/*!
    Returns the position of the first character of the cell, or 0 for an invalid cell.
*/
int QTextTableCell::firstPosition() const {
    const QTextDocumentPrivate *d = nullptr;
    std::size_t index = 0;
    const TableInfo *info = isValid() ? tableData(m_table, &d, &index) : nullptr;
    if (!info)
        return 0;
    const auto block = static_cast<std::size_t>(info->first) + static_cast<std::size_t>(m_row);
    const std::vector<int> starts = QTextDocumentPrivate::cellStarts(d->blocks[block]);
    const auto column = std::min(static_cast<std::size_t>(m_column), starts.size() - 2);
    return d->blockPosition(block) + starts[column];
}

/*!
    Returns the position after the last character of the cell, or 0 for an invalid cell.
*/
int QTextTableCell::lastPosition() const {
    const QTextDocumentPrivate *d = nullptr;
    std::size_t index = 0;
    const TableInfo *info = isValid() ? tableData(m_table, &d, &index) : nullptr;
    if (!info)
        return 0;
    const auto block = static_cast<std::size_t>(info->first) + static_cast<std::size_t>(m_row);
    const std::vector<int> starts = QTextDocumentPrivate::cellStarts(d->blocks[block]);
    const auto column = std::min(static_cast<std::size_t>(m_column), starts.size() - 2);
    return d->blockPosition(block) + starts[column + 1] - 1;
}

/*!
    Returns a cursor at the start of the cell, or a null cursor for an invalid cell.
*/
QTextCursor QTextTableCell::firstCursorPosition() const {
    if (!isValid())
        return QTextCursor();
    QTextCursor cursor(m_table->document());
    cursor.setPosition(firstPosition());
    return cursor;
}

/*!
    Returns a cursor at the end of the text of the cell, or a null cursor for an invalid cell.
*/
QTextCursor QTextTableCell::lastCursorPosition() const {
    if (!isValid())
        return QTextCursor();
    QTextCursor cursor(m_table->document());
    cursor.setPosition(lastPosition());
    return cursor;
}

/*!
    Returns the character format of the text at the start of the cell.
*/
QTextCharFormat QTextTableCell::format() const {
    if (!isValid())
        return QTextCharFormat();
    QTextCursor cursor = firstCursorPosition();
    cursor.movePosition(QTextCursor::NextCharacter);
    return firstPosition() == lastPosition() ? cursor.blockCharFormat() : cursor.charFormat();
}

/*!
    Merges \a format into the character format of the text of the cell.
*/
void QTextTableCell::setFormat(const QTextCharFormat &format) {
    if (!isValid() || firstPosition() == lastPosition())
        return;
    QTextCursor cursor = firstCursorPosition();
    cursor.setPosition(lastPosition(), QTextCursor::KeepAnchor);
    cursor.mergeCharFormat(format);
}

#include "moc_qtextlist.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
