// MIT License - see LICENSE
//
// Tests for editing rich text in Nt GUI: QTextCursor on a QTextDocument, with character and paragraph formats,
// QTextDocumentFragment, QTextList, the cells, rows and columns of QTextTable, undo and redo, find() and clone().
#include <QtCore>
#include <QtGui/qguiapplication.h>
#include <QtGui/qtextcursor.h>
#include <QtGui/qtextdocument.h>
#include <QtGui/qtextdocumentfragment.h>
#include <QtGui/qtextformat.h>
#include <QtGui/qtextlist.h>
#include <QtGui/qtexttable.h>
#include <QtTest/qsignalspy.h>

#include <cstdio>

static int g_failures = 0;
#define CHECK(cond)                                                                                                    \
    do {                                                                                                               \
        if (!(cond)) {                                                                                                 \
            std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);                                                \
            ++g_failures;                                                                                              \
        }                                                                                                              \
    } while (0)

namespace {

QTextCharFormat bold() {
    QTextCharFormat format;
    format.setFontWeight(QFont::Bold);
    return format;
}

void testInsertAndMove() {
    QTextDocument document;
    QTextCursor cursor(&document);
    CHECK(!cursor.isNull());
    CHECK(cursor.document() == &document);
    cursor.insertText("Hello world");
    CHECK(document.toPlainText() == QString("Hello world"));
    CHECK(cursor.position() == 11);
    CHECK(cursor.atEnd());
    cursor.insertBlock();
    cursor.insertText("Second");
    CHECK(document.blockCount() == 2);
    CHECK(cursor.blockNumber() == 1);
    CHECK(cursor.columnNumber() == 6);
    CHECK(cursor.block().text() == QString("Second"));

    cursor.movePosition(QTextCursor::Start);
    CHECK(cursor.atStart());
    cursor.movePosition(QTextCursor::EndOfWord, QTextCursor::KeepAnchor);
    CHECK(cursor.selectedText() == QString("Hello"));
    cursor.movePosition(QTextCursor::NextBlock);
    CHECK(cursor.position() == 12);
    cursor.movePosition(QTextCursor::End, QTextCursor::KeepAnchor);
    CHECK(cursor.selectedText() == QString("Second"));
    cursor.select(QTextCursor::Document);
    // Blocks are parted by the paragraph separator in the selected text, as in Qt.
    CHECK(cursor.selectedText() == QString("Hello world") + QChar(0x2029) + QString("Second"));
    cursor.setPosition(2);
    cursor.select(QTextCursor::WordUnderCursor);
    CHECK(cursor.selectedText() == QString("Hello"));
    cursor.movePosition(QTextCursor::Down);
    CHECK(cursor.blockNumber() == 1);

    cursor.setPosition(5);
    cursor.deletePreviousChar();
    CHECK(document.toPlainText().startsWith("Hell world"));
    cursor.deleteChar();
    CHECK(document.toPlainText().startsWith("Hellworld"));
    // Deleting the end of a block joins it with the next.
    cursor.movePosition(QTextCursor::EndOfBlock);
    cursor.deleteChar();
    CHECK(document.blockCount() == 1);
    CHECK(document.toPlainText() == QString("HellworldSecond"));

    QTextCursor frameCursor(document.rootFrame());
    CHECK(frameCursor.position() == 0);
    QTextCursor blockCursor(document.firstBlock());
    CHECK(blockCursor.position() == 0);
}

void testCharFormats() {
    QTextDocument document;
    QTextCursor cursor(&document);
    cursor.insertText("plain ");
    cursor.insertText("strong", bold());
    cursor.insertText(" tail");
    // Text typed after bold text is bold too: the format of the text before the cursor.
    QTextCursor check(&document);
    check.setPosition(9);
    CHECK(check.charFormat().fontWeight() == QFont::Bold);
    check.setPosition(3);
    CHECK(check.charFormat().fontWeight() == QFont::Normal);
    // " tail" was typed after "strong", so it is bold as well.
    check.setPosition(document.characterCount() - 1);
    CHECK(check.charFormat().fontWeight() == QFont::Bold);

    // setCharFormat over a selection.
    check.setPosition(12);
    check.setPosition(17, QTextCursor::KeepAnchor);
    check.setCharFormat(QTextCharFormat());
    check.setPosition(16);
    CHECK(check.charFormat().fontWeight() == QFont::Normal);
    check.setPosition(10);
    CHECK(check.charFormat().fontWeight() == QFont::Bold);

    // mergeCharFormat keeps what is there.
    QTextCharFormat italic;
    italic.setFontItalic(true);
    check.setPosition(6);
    check.setPosition(12, QTextCursor::KeepAnchor);
    check.mergeCharFormat(italic);
    check.setPosition(9);
    CHECK(check.charFormat().fontItalic());
    CHECK(check.charFormat().fontWeight() == QFont::Bold);
    CHECK(document.toHtml().contains("italic"));

    // Without a selection, the format is the one of what is typed next.
    QTextCursor typing(&document);
    typing.movePosition(QTextCursor::End);
    QTextCharFormat red;
    red.setForeground(QColor(Qt::red));
    typing.setCharFormat(red);
    CHECK(typing.charFormat().foreground().color() == QColor(Qt::red));
    typing.insertText("!");
    check.setPosition(document.characterCount() - 1);
    CHECK(check.charFormat().foreground().color() == QColor(Qt::red));
    // Moving drops the pending format.
    typing.setCharFormat(bold());
    typing.movePosition(QTextCursor::Start);
    CHECK(typing.charFormat().fontWeight() == QFont::Normal);

    // The fragments of the block follow the formats.
    int fragments = 0;
    for (QTextBlock::iterator it = document.firstBlock().begin(); !it.atEnd(); ++it)
        ++fragments;
    CHECK(fragments >= 4);
}

void testBlockFormats() {
    QTextDocument document;
    QTextCursor cursor(&document);
    cursor.insertText("one");
    cursor.insertBlock();
    cursor.insertText("two");
    cursor.insertBlock();
    cursor.insertText("three");
    cursor.setPosition(1);
    cursor.setPosition(6, QTextCursor::KeepAnchor);
    QTextBlockFormat centered;
    centered.setAlignment(Qt::AlignHCenter);
    cursor.mergeBlockFormat(centered);
    CHECK(document.findBlockByNumber(0).blockFormat().alignment() == Qt::AlignHCenter);
    CHECK(document.findBlockByNumber(1).blockFormat().alignment() == Qt::AlignHCenter);
    CHECK(document.findBlockByNumber(2).blockFormat().alignment() != Qt::AlignHCenter);
    CHECK(cursor.blockFormat().alignment() == Qt::AlignHCenter);

    // A new block takes the paragraph format of the block it is made from.
    QTextCursor end(&document);
    end.setPosition(3);
    end.insertBlock();
    CHECK(document.findBlockByNumber(1).blockFormat().alignment() == Qt::AlignHCenter);

    QTextBlockFormat indented;
    indented.setIndent(2);
    end.insertBlock(indented);
    CHECK(end.blockFormat().indent() == 2);

    QTextCharFormat big;
    big.setFontPointSize(20);
    end.setBlockCharFormat(big);
    CHECK(end.blockCharFormat().fontPointSize() == 20);
    CHECK(document.findBlock(end.position()).charFormat().fontPointSize() == 20);
}

void testFragments() {
    QTextDocument source;
    QTextCursor cursor(&source);
    cursor.insertText("Copy ");
    cursor.insertText("this", bold());
    cursor.insertBlock();
    cursor.insertText("and that");
    cursor.select(QTextCursor::Document);
    const QTextDocumentFragment fragment = cursor.selection();
    CHECK(!fragment.isEmpty());
    CHECK(fragment.toPlainText() == QString("Copy this\nand that"));
    CHECK(fragment.toRawText() == QString("Copy this") + QChar(0x2029) + QString("and that"));
    CHECK(fragment.toHtml().contains("this"));

    QTextDocument target;
    QTextCursor into(&target);
    into.insertText("[");
    into.insertFragment(fragment);
    into.insertText("]");
    CHECK(target.toPlainText() == QString("[Copy this\nand that]"));
    QTextCursor check(&target);
    check.setPosition(7);
    CHECK(check.charFormat().fontWeight() == QFont::Bold);

    // A copy shares the fragment.
    const QTextDocumentFragment copy = fragment;
    CHECK(copy.toPlainText() == fragment.toPlainText());
    CHECK(QTextDocumentFragment().isEmpty());
    CHECK(QTextDocumentFragment(&source).toPlainText() == source.toPlainText());
    CHECK(QTextDocumentFragment(cursor).toPlainText() == fragment.toPlainText());

    CHECK(QTextDocumentFragment::fromPlainText("a\nb").toRawText() == QString("a") + QChar(0x2029) + "b");
    CHECK(QTextDocumentFragment::fromHtml("<b>x</b>y").toPlainText() == QString("xy"));
    CHECK(QTextDocumentFragment::fromMarkdown("**md**").toPlainText() == QString("md"));
    CHECK(QTextDocumentFragment::fromMarkdown("# Title").toMarkdown().contains("Title"));

    QTextDocument markdown;
    QTextCursor m(&markdown);
    m.insertMarkdown("Some *emphasis*");
    CHECK(markdown.toPlainText() == QString("Some emphasis"));
}

void testLists() {
    QTextDocument document;
    QTextCursor cursor(&document);
    cursor.insertText("Intro");
    QTextList *list = cursor.insertList(QTextListFormat::ListDecimal);
    CHECK(list != nullptr);
    cursor.insertText("first");
    cursor.insertBlock();
    cursor.insertText("second");
    cursor.insertBlock();
    cursor.insertText("third");
    CHECK(cursor.currentList() == list);
    CHECK(list->count() == 3);
    CHECK(list->item(0).text() == QString("first"));
    CHECK(list->itemNumber(list->item(2)) == 2);
    CHECK(list->itemText(list->item(1)) == QString("2."));
    CHECK(document.firstBlock().textList() == nullptr);
    CHECK(list->format().style() == QTextListFormat::ListDecimal);

    QTextListFormat format = list->format();
    format.setStyle(QTextListFormat::ListUpperAlpha);
    list->setFormat(format);
    CHECK(list->itemText(list->item(2)) == QString("C."));
    CHECK(document.findBlockByNumber(2).textList() == list);

    list->removeItem(1);
    // The list is parted by the block that left it: its first item stays, the third starts a list of its own.
    CHECK(document.findBlockByNumber(2).textList() == nullptr);
    CHECK(list->count() == 1);
    QTextList *after = document.findBlockByNumber(3).textList();
    CHECK(after != nullptr);
    CHECK(after->count() == 1);
    after->add(document.findBlockByNumber(2));
    CHECK(document.findBlockByNumber(2).textList() != nullptr);
    CHECK(document.findBlockByNumber(1).textList()->count() == 3);

    // Making a list of a selection, and the HTML it writes.
    QTextDocument plain;
    plain.setPlainText("a\nb\nc");
    QTextCursor all(&plain);
    all.select(QTextCursor::Document);
    QTextList *bullets = all.createList(QTextListFormat::ListDisc);
    CHECK(bullets != nullptr);
    CHECK(bullets->count() == 3);
    CHECK(bullets->itemText(bullets->item(0)).isEmpty());
    CHECK(plain.toHtml().contains("<ul"));
    CHECK(plain.toMarkdown().contains("- a") || plain.toMarkdown().contains("* a"));

    // A list read from HTML is a QTextList too.
    QTextDocument html;
    html.setHtml("<ol start=\"4\"><li>four</li><li>five</li></ol>");
    QTextList *read = html.firstBlock().textList();
    CHECK(read != nullptr);
    CHECK(read && read->count() == 2);
    CHECK(read && read->itemText(read->item(1)) == QString("5."));
}

void testTables() {
    QTextDocument document;
    QTextCursor cursor(&document);
    cursor.insertText("Before");
    QTextTable *table = cursor.insertTable(2, 3);
    CHECK(table != nullptr);
    if (!table)
        return;
    CHECK(table->rows() == 2);
    CHECK(table->columns() == 3);
    CHECK(cursor.currentTable() == table);
    CHECK(cursor.currentFrame() == table);
    CHECK(table->cellAt(0, 0).firstPosition() == cursor.position());
    cursor.insertText("Name");
    cursor.movePosition(QTextCursor::NextCell);
    cursor.insertText("Value");
    CHECK(table->cellAt(cursor).column() == 1);
    cursor.movePosition(QTextCursor::NextRow);
    CHECK(table->cellAt(cursor).row() == 1);
    CHECK(table->cellAt(cursor).column() == 0);
    cursor.movePosition(QTextCursor::PreviousCell);
    CHECK(table->cellAt(cursor).row() == 0);
    CHECK(table->cellAt(cursor).column() == 2);

    QTextTableCell cell = table->cellAt(0, 1);
    CHECK(cell.isValid());
    CHECK(cell.rowSpan() == 1);
    QTextCursor inCell = cell.firstCursorPosition();
    inCell.setPosition(cell.lastPosition(), QTextCursor::KeepAnchor);
    CHECK(inCell.selectedText() == QString("Value"));
    CHECK(!table->cellAt(5, 0).isValid());
    CHECK(table->cellAt(0, 0) != table->cellAt(0, 1));

    // Typing a new line in a cell keeps the row.
    QTextCursor typing = table->cellAt(1, 1).firstCursorPosition();
    typing.insertText("two\nlines");
    CHECK(table->rows() == 2);
    CHECK(table->cellAt(1, 1).firstCursorPosition().block().text().contains(QChar(0x2028)));
    // Backspace at the start of a cell does not join the cells.
    QTextCursor back = table->cellAt(1, 2).firstCursorPosition();
    back.deletePreviousChar();
    CHECK(table->columns() == 3);

    table->insertRows(1, 2);
    CHECK(table->rows() == 4);
    table->appendRows(1);
    CHECK(table->rows() == 5);
    table->insertColumns(0, 1);
    CHECK(table->columns() == 4);
    QTextCursor name = table->cellAt(0, 1).firstCursorPosition();
    name.setPosition(table->cellAt(0, 1).lastPosition(), QTextCursor::KeepAnchor);
    CHECK(name.selectedText() == QString("Name"));
    table->appendColumns(1);
    CHECK(table->columns() == 5);
    table->removeColumns(0, 1);
    CHECK(table->columns() == 4);
    QTextCursor nameAgain = table->cellAt(0, 0).firstCursorPosition();
    nameAgain.setPosition(table->cellAt(0, 0).lastPosition(), QTextCursor::KeepAnchor);
    CHECK(nameAgain.selectedText() == QString("Name"));
    table->removeRows(1, 3);
    CHECK(table->rows() == 2);
    table->resize(3, 2);
    CHECK(table->rows() == 3);
    CHECK(table->columns() == 2);
    CHECK(table->format().columns() == 2);
    CHECK(document.toHtml().contains("<table"));

    QTextCursor rowCursor = table->cellAt(1, 1).firstCursorPosition();
    CHECK(table->rowStart(rowCursor).position() == table->cellAt(1, 0).firstPosition());
    CHECK(table->rowEnd(rowCursor).position() == table->cellAt(1, 1).lastPosition());

    // A selection over cells.
    QTextCursor cells = table->cellAt(0, 0).firstCursorPosition();
    cells.setPosition(table->cellAt(1, 1).firstPosition(), QTextCursor::KeepAnchor);
    int row = 0, rows = 0, column = 0, columns = 0;
    cells.selectedTableCells(&row, &rows, &column, &columns);
    CHECK(row == 0 && rows == 2 && column == 0 && columns == 2);
    CHECK(cells.hasComplexSelection());

    table->removeRows(0, table->rows());
    CHECK(document.rootFrame()->childFrames().isEmpty());
    CHECK(document.toPlainText().startsWith("Before"));
}

void testUndoRedo() {
    QTextDocument document;
    CHECK(document.isUndoRedoEnabled());
    QSignalSpy undoSpy(&document, &QTextDocument::undoAvailable);
    QTextCursor cursor(&document);
    cursor.insertText("H");
    cursor.insertText("i");
    cursor.insertText("!");
    CHECK(document.isUndoAvailable());
    CHECK(undoSpy.count() == 1);
    // Typing is one step.
    CHECK(document.availableUndoSteps() == 1);
    CHECK(document.isModified());
    document.undo(&cursor);
    CHECK(document.toPlainText().isEmpty());
    CHECK(!document.isModified());
    CHECK(document.isRedoAvailable());
    document.redo(&cursor);
    CHECK(document.toPlainText() == QString("Hi!"));
    CHECK(cursor.position() == 3);

    // An edit block is one step.
    cursor.beginEditBlock();
    cursor.insertText(" one");
    cursor.insertBlock();
    cursor.insertText("two");
    cursor.endEditBlock();
    const int steps = document.availableUndoSteps();
    document.undo();
    CHECK(document.toPlainText() == QString("Hi!"));
    CHECK(document.availableUndoSteps() == steps - 1);

    // A format change can be undone.
    cursor.select(QTextCursor::Document);
    cursor.setCharFormat(bold());
    QTextCursor check(&document);
    check.setPosition(1);
    CHECK(check.charFormat().fontWeight() == QFont::Bold);
    document.undo();
    check.setPosition(1);
    CHECK(check.charFormat().fontWeight() == QFont::Normal);

    // joinPreviousEditBlock() goes into the last step.
    QTextCursor end(&document);
    end.movePosition(QTextCursor::End);
    end.insertText(" more");
    const int before = document.availableUndoSteps();
    end.joinPreviousEditBlock();
    end.insertText(" joined");
    end.endEditBlock();
    CHECK(document.availableUndoSteps() == before);
    document.undo();
    CHECK(document.toPlainText() == QString("Hi!"));

    // setModified(false) marks the contents as saved: undo back to them is unmodified.
    end.movePosition(QTextCursor::End);
    end.insertBlock();
    document.setModified(false);
    end.insertText("x");
    CHECK(document.isModified());
    document.undo();
    CHECK(!document.isModified());

    document.clearUndoRedoStacks();
    CHECK(!document.isUndoAvailable());
    document.setUndoRedoEnabled(false);
    end.insertText("y");
    CHECK(!document.isUndoAvailable());

    // New contents start a new history.
    document.setUndoRedoEnabled(true);
    end.insertText("z");
    document.setPlainText("fresh");
    CHECK(!document.isUndoAvailable());
}

void testCursorsFollow() {
    QTextDocument document;
    document.setPlainText("abc def");
    QTextCursor watcher(&document);
    watcher.setPosition(4);
    QTextCursor editor(&document);
    editor.insertText("XY");
    CHECK(watcher.position() == 6);
    editor.setPosition(0);
    editor.setPosition(3, QTextCursor::KeepAnchor);
    editor.removeSelectedText();
    CHECK(watcher.position() == 3);
    // A cursor at the place where text is inserted moves after it, unless it keeps its position.
    QTextCursor same(&document);
    same.setPosition(editor.position());
    QTextCursor stays(&document);
    stays.setPosition(editor.position());
    stays.setKeepPositionOnInsert(true);
    CHECK(stays.keepPositionOnInsert());
    editor.insertText("++");
    CHECK(same.position() == 2);
    CHECK(stays.position() == 0);
    // A copy follows on its own, and is a copy until one of them moves.
    QTextCursor copy = watcher;
    CHECK(copy.isCopyOf(watcher));
    copy.movePosition(QTextCursor::NextCharacter);
    CHECK(!copy.isCopyOf(watcher));
    QTextCursor moved = std::move(copy);
    editor.setPosition(0);
    editor.insertText("!");
    CHECK(moved.position() == watcher.position() + 1);
    CHECK(watcher < moved);
    // A cursor of a deleted document is null.
    QTextCursor orphan;
    {
        QTextDocument temporary;
        orphan = QTextCursor(&temporary);
        CHECK(!orphan.isNull());
    }
    CHECK(orphan.isNull());
}

void testFind() {
    QTextDocument document;
    document.setPlainText("The cat sat.\nA Cat, a catalog.");
    QTextCursor found = document.find("cat");
    CHECK(!found.isNull());
    CHECK(found.selectionStart() == 4);
    found = document.find("cat", found);
    CHECK(found.blockNumber() == 1);
    CHECK(found.selectedText() == QString("Cat"));
    found = document.find("cat", found, QTextDocument::FindCaseSensitively);
    CHECK(found.selectedText() == QString("cat"));
    CHECK(found.selectionStart() == document.findBlockByNumber(1).position() + 9);
    found = document.find("cat", 0, QTextDocument::FindWholeWords | QTextDocument::FindCaseSensitively);
    CHECK(found.selectionStart() == 4);
    found = document.find("cat", found, QTextDocument::FindWholeWords | QTextDocument::FindCaseSensitively);
    CHECK(found.isNull());
    found = document.find("cat", document.characterCount() - 1, QTextDocument::FindBackward);
    CHECK(found.selectedText() == QString("cat"));
    CHECK(found.blockNumber() == 1);
    found = document.find(QRegularExpression("s\\w+"));
    CHECK(found.selectedText() == QString("sat"));
    found = document.find(QRegularExpression("[Cc]at"), document.characterCount() - 1, QTextDocument::FindBackward);
    CHECK(found.selectionStart() == document.findBlockByNumber(1).position() + 9);
    CHECK(document.find("dog").isNull());
}

void testCloneAndRaw() {
    QTextDocument document;
    document.setHtml("<p>One <b>bold</b></p><p>Two</p>");
    document.setMetaInformation(QTextDocument::DocumentTitle, "Notes");
    QTextDocument *copy = document.clone();
    CHECK(copy->toPlainText() == document.toPlainText());
    CHECK(copy->metaInformation(QTextDocument::DocumentTitle) == QString("Notes"));
    CHECK(copy->toHtml().contains("font-weight"));
    QTextCursor change(copy);
    change.insertText("Changed ");
    CHECK(document.toPlainText().startsWith("One"));
    delete copy;
    CHECK(document.toRawText() == QString("One bold") + QChar(0x2029) + QString("Two"));
}

} // namespace

int main(int argc, char **argv) {
    QGuiApplication app(argc, argv);
    testInsertAndMove();
    testCharFormats();
    testBlockFormats();
    testFragments();
    testLists();
    testTables();
    testUndoRedo();
    testCursorsFollow();
    testFind();
    testCloneAndRaw();
    if (g_failures == 0)
        std::printf("all rich text editing tests passed\n");
    return g_failures == 0 ? 0 : 1;
}
