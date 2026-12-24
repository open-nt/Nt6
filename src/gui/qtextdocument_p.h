// MIT License - see LICENSE
#pragma once

#include <QtCore/qhash.h>
#include <QtCore/qpointer.h>
#include <QtCore/qurl.h>
#include <QtGui/qfont.h>
#include <QtGui/qtextdocument.h>
#include <QtGui/qtextformat.h>
#include <QtGui/qtextlayout.h>
#include <QtGui/qtextlist.h>
#include <QtGui/qtextobject.h>
#include <QtGui/qtextoption.h>
#include <QtGui/qtexttable.h>

#include <algorithm>
#include <memory>
#include <vector>

class QImage;
class QPainter;
class QTextCursor;

namespace QtPrivate {

// The formats that a QSyntaxHighlighter gave block `block` of `document`, drawn over the block's own; the editors
// draw them too.
QList<QTextLayout::FormatRange> additionalFormats(const QTextDocument *document, int block);
void setAdditionalFormats(QTextDocument *document, int block, const QList<QTextLayout::FormatRange> &formats);
// Whether any block of `document` has such formats.
bool hasAdditionalFormats(const QTextDocument *document);

// A paragraph of a QTextDocument.
struct TextBlockData {
    QString text; // a line break inside it is U+2028
    QList<QTextLayout::FormatRange> formats;
    QTextBlockFormat format;
    int listStyle = 0;          // QTextListFormat::Style, or 0 for a block that is not in a list
    int listNumber = 0;         // of an item of a numbered list
    int listLevel = 0;          // the depth of the lists that the block is in
    bool rule = false;          // a horizontal line
    bool collapsed = false;     // while reading HTML: the text ends with a space that stands for white space
    int table = -1;             // the table that the block is a row of
    QTextCharFormat charFormat; // the block character format: what is typed into the block while it is empty
    std::unique_ptr<QTextLayout> layout;
    QList<QTextLayout::FormatRange> extraFormats; // a QSyntaxHighlighter's, drawn over `formats`
    int userState = -1;
    std::unique_ptr<QTextBlockUserData> userData;
    qreal y = 0;
    qreal left = 0;
    qreal height = 0;

    // A copy of the contents, for undo and for fragments: everything but the layout, the highlighter's formats
    // and the user data.
    TextBlockData copy() const {
        TextBlockData b;
        b.text = text;
        b.formats = formats;
        b.format = format;
        b.listStyle = listStyle;
        b.listNumber = listNumber;
        b.listLevel = listLevel;
        b.rule = rule;
        b.table = table;
        b.charFormat = charFormat;
        b.userState = userState;
        return b;
    }
};

// The rectangle of the text cursor at `position` of `document`, as it is laid out: as tall as the line, and `width`
// wide.
QRectF cursorRect(const QTextDocument *document, int position, qreal width = 1);
// The position of `document` at `point`: the nearest one, or with `exact` -1 if the point is on no line of text.
int hitTest(const QTextDocument *document, const QPointF &point, bool exact = false);
// The position `lines` lines, as laid out, below `position` (above for a negative number), at the same x.
int verticalMove(const QTextDocument *document, int position, int lines);
// The start, or with `end` the end, of the line, as laid out, that `position` is on.
int lineEdge(const QTextDocument *document, int position, bool end);

// The part of `block` from `start` to `end`, with its formats and its paragraph format.
TextBlockData cutBlock(const TextBlockData &block, int start, int end);

// A table of the document: its rows are the blocks from `first` to `last`, its cells parted by tabs.
struct TextTableData {
    int first = -1;
    int last = -1;
    int rows = 0;
    int columns = 0;
    int column = 0; // while reading HTML: the cells of the current row so far
    QTextTableFormat format;
    bool markdown = false; // a table of setMarkdown(): drawn in the colours of the text, like the palette's
    // Whether the table is drawn in the colours of the text: one of setMarkdown() whose border has no colour given.
    bool themed() const { return markdown && !format.hasProperty(QTextFormat::FrameBorderBrush); }
    // As laid out:
    qreal x = 0;               // the left edge
    std::vector<qreal> edges;  // the left edge of each column, from the left edge of the table, and its right edge
    std::vector<qreal> widths; // the width of the text of each column
    qreal bottom = 0;
    std::vector<qreal> rowTops;
};

// A list of the document, worked out from the blocks: its items, in order.
struct TextListData {
    std::vector<int> blocks;
    int style = 0;
    int level = 1;
};

// What a fragment holds: blocks, and the tables that they are rows of, numbered from 0.
struct TextFragmentData {
    std::vector<TextBlockData> blocks;
    std::vector<TextTableData> tables;
};

// The contents of a document as they were, for undo and redo.
struct TextDocumentState {
    TextFragmentData contents;
    int position = 0; // of the cursor that made the change, before it
    int anchor = 0;
    int after = 0; // where the change ends
    int revision = 0;
};

} // namespace QtPrivate

class QTextDocumentPrivate {
public:
    using Block = QtPrivate::TextBlockData;
    using TableInfo = QtPrivate::TextTableData;

    explicit QTextDocumentPrivate(QTextDocument *document) : q(document), layoutObject(document) {}
    ~QTextDocumentPrivate();
    QTextDocumentPrivate(const QTextDocumentPrivate &) = delete;
    QTextDocumentPrivate &operator=(const QTextDocumentPrivate &) = delete;

    QTextDocument *q;
    std::vector<Block> blocks;
    QFont font;
    QTextOption option;
    QString title;
    QString url;
    qreal textWidth = -1;
    qreal margin = 4;
    QAbstractTextDocumentLayout layoutObject;
    bool laidOut = false;
    QSizeF laidOutSize;
    std::vector<TableInfo> tables;
    std::vector<TableInfo> parsedTables;    // the tables of the HTML being read, for setBlocks()
    bool readingMarkdown = false;           // parseHtml() reads the HTML of setMarkdown()
    QTextFrame *root = nullptr;             // a child of the document
    std::vector<QTextTable *> tableObjects; // children of the root frame, one for each of the tables
    std::vector<QtPrivate::TextListData> lists;
    std::vector<QTextList *> listObjects; // children of the document, one for each of the lists
    QString styleSheet;
    struct StyleRule {
        QStringList parts; // a selector: its simple selectors, the element itself last
        QString declarations;
    };
    std::vector<StyleRule> styleRules;
    QHash<QString, QVariant> resources;       // added with addResource(), by URL
    QHash<QString, QVariant> cachedResources; // loaded with loadResource(), by URL
    QUrl baseUrl;

    // What QAbstractTextDocumentLayout::draw() draws over the text: selections and the cursor.
    const QAbstractTextDocumentLayout::PaintContext *paintContext = nullptr;
    // The cursors of the document, which follow its changes.
    std::vector<QTextCursor *> cursors;
    // The editor whose plain text the document is (a QPlainTextEdit's): its cursors work on the editor.
    QPointer<QObject> cursorEditor;

    // Undo and redo.
    bool undoRedoEnabled = true;
    std::vector<QtPrivate::TextDocumentState> undoStack;
    std::vector<QtPrivate::TextDocumentState> redoStack;
    int editBlockDepth = 0;
    bool editBlockRecorded = false; // the open edit block has put the state before it on the stack
    int revision = 0;               // of the contents: a new one for each change
    int cleanRevision = 0;          // the revision that setModified(false) saw
    int nextRevision = 1;
    int typingEnd = -1; // where the text typed last ends, while typing goes on in one step of undo

    int characters() const {
        int count = 0;
        for (const Block &block : blocks)
            count += static_cast<int>(block.text.size()) + 1;
        return count;
    }
    // Makes `fresh`, with parsedTables, the whole contents, as setPlainText(), setHtml() and clear() do. The undo
    // history is cleared.
    void setBlocks(std::vector<Block> &&fresh);
    QTextFrame *rootFrame() {
        if (!root)
            root = new QTextFrame(q);
        return root;
    }
    // Makes the QTextTable and QTextList objects match the tables and lists, keeping the objects that are there.
    void rebuildFrames();
    // Works out the lists from the blocks, and numbers their items.
    void rebuildLists();
    void tableFormatChanged(const QTextTable *table);
    void listFormatChanged(const QTextList *list);
    void ensureLayout();
    void parseHtml(const QString &html);
    // The blocks of `html`, with its tables in parsedTables; the title goes to `title`.
    std::vector<Block> htmlBlocks(const QString &html);
    // Puts `fragment` in the place of the characters from `from` to `to`; with `isHtml` it is HTML, otherwise
    // plain text in the character format `format`. Returns the position after it.
    int replace(int from, int to, const QString &fragment, bool isHtml, const QTextCharFormat &format = {},
                const QTextCursor *cursor = nullptr);
    // Puts the blocks of `fragment` in the place of the characters from `from` to `to`. Returns the position after
    // them.
    int replaceWithFragment(int from, int to, QtPrivate::TextFragmentData &&fragment,
                            const QTextCursor *cursor = nullptr, bool typing = false);
    // The blocks and tables of the characters from `from` to `to`.
    QtPrivate::TextFragmentData copyRange(int from, int to) const;
    // All the contents.
    QtPrivate::TextFragmentData contents() const;
    QString markdown() const;
    QString blockHtml(const Block &block) const;
    static QTextDocumentPrivate *get(const QTextDocument *document) { return document->d.get(); }

    // The block that `pos` is in, and the place in it; the last block for a position past the end.
    void locate(int pos, std::size_t *block, int *offset) const;
    // The position of the start of block `index`.
    int blockPosition(std::size_t index) const;

    // Changes the character format of the characters from `from` to `to`: sets it to `format`, or merges `format`
    // into it.
    void applyCharFormat(int from, int to, const QTextCharFormat &format, bool merge, const QTextCursor *cursor);
    // Sets or merges the paragraph format of the blocks from `first` to `last`.
    void applyBlockFormat(std::size_t first, std::size_t last, const QTextBlockFormat &format, bool merge,
                          const QTextCursor *cursor);
    // Sets or merges the block character format of the blocks from `first` to `last`.
    void applyBlockCharFormat(std::size_t first, std::size_t last, const QTextCharFormat &format, bool merge,
                              const QTextCursor *cursor);
    // Puts the blocks from `first` to `last` into a list of `format`, or out of their list if it has no style.
    void applyListFormat(std::size_t first, std::size_t last, const QTextListFormat &format, const QTextCursor *cursor);

    // A change of the contents: beginChange() before it, endChange() after. `from`, `removed` and `added` are what
    // contentsChange() reports and how the cursors move; a change of formats removes and adds the same characters.
    // With `typingAt`, the change types at that position, and goes into the step of undo of the typing before it.
    void beginChange(const QTextCursor *cursor, int typingAt = -1);
    void endChange(int from, int removed, int added, const QTextCursor *cursor, int typedEnd = -1,
                   bool textChanged = true);
    // Moves the cursors for a change: from `from`, `removed` characters gave way to `added` others.
    void adjustCursors(int from, int removed, int added);
    // Emits modificationChanged() if the document became modified, or unmodified by undo or redo.
    void updateModified();
    // Sets the first and last row of each table again, after rows were added or removed.
    void renumberTables();

    // Undo and redo.
    QtPrivate::TextDocumentState state(int position, int anchor) const;
    void restore(QtPrivate::TextDocumentState &&state);
    bool undoRedo(bool undo, QTextCursor *cursor);
    void beginEditBlock(bool join, const QTextCursor *cursor);
    void endEditBlock();
    void clearUndo();

    // The image of `format`, or a null image if it cannot be loaded.
    QImage loadImage(const QTextImageFormat &format) const;
    // The size that an image is shown at, with a text `width` to fit into (0 for none), given the natural size of
    // the image (empty if it is missing).
    static QSizeF imageSize(const QTextImageFormat &format, const QSizeF &natural, qreal width);
    // Draws the images of `block` over its laid-out text.
    void drawImages(QPainter *painter, const Block &block) const;
    // The format of the character at `pos` of `block`.
    static QTextCharFormat formatAt(const Block &block, int pos);
    // The end of the fragment of `block` that starts at `start`.
    static int fragmentEnd(const Block &block, int start);
    // Where each cell of a table row starts in the text of `block`, and the end of the text after the last one:
    // one more place than the row has cells.
    static std::vector<int> cellStarts(const Block &block);

private:
    bool m_hadUndo = false;
    bool m_hadRedo = false;
    bool m_pushed = false;
    // Emits the signals of undo and redo that changed.
    void undoSignals();
};
