// MIT License - see LICENSE
//
// Tests for QSyntaxHighlighter and what it needs: QTextBlock's user state and data, QTextDocument::contentsChange()
// and markContentsDirty(), QTextOption's flags, and QPlainTextEdit measuring and drawing a highlighter's formats and
// the white space that the document's text option shows. Offscreen; checks of drawn text are skipped where the build
// draws no text.
#include <QtCore/qregularexpression.h>
#include <QtGui/qfontmetrics.h>
#include <QtGui/qpainter.h>
#include <QtGui/qsyntaxhighlighter.h>
#include <QtGui/qtextdocument.h>
#include <QtGui/qtextoption.h>
#include <QtWidgets/qapplication.h>
#include <QtWidgets/qplaintextedit.h>
#include <QtWidgets/qtextcursor.h>
#include <QtWidgets/qtextedit.h>

#include <cstdio>

static int g_failures = 0;
#define CHECK(cond)                                                                                                    \
    do {                                                                                                               \
        if (!(cond)) {                                                                                                 \
            std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);                                                \
            ++g_failures;                                                                                              \
        }                                                                                                              \
    } while (false)

namespace {

bool textIsDrawn() {
    QImage image(40, 40, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::white);
    QPainter painter(&image);
    painter.setPen(Qt::black);
    painter.drawText(QRect(0, 0, 40, 40), Qt::AlignCenter, QStringLiteral("M"));
    painter.end();
    for (int y = 0; y < image.height(); ++y)
        for (int x = 0; x < image.width(); ++x)
            if (image.pixelColor(x, y).red() < 128)
                return true;
    return false;
}

int g_deleted = 0;
struct Data : QTextBlockUserData {
    explicit Data(int v) : value(v) {}
    ~Data() override { ++g_deleted; }
    int value;
};

// Digits in green; "/*" to "*/" in grey italics, also over several blocks (state 1 inside a comment); "**" bold.
class Highlighter : public QSyntaxHighlighter {
public:
    using QSyntaxHighlighter::QSyntaxHighlighter;
    int calls = 0;
    int outsideBlock = 0;
    QList<int> previousStates;

protected:
    void highlightBlock(const QString &text) override {
        ++calls;
        previousStates.append(previousBlockState());
        static const QRegularExpression digits(QStringLiteral("[0-9]+"));
        for (auto it = digits.globalMatch(text); it.hasNext();) {
            const QRegularExpressionMatch m = it.next();
            setFormat(int(m.capturedStart()), int(m.capturedLength()), QColor(Qt::green));
        }
        static const QRegularExpression bold(QStringLiteral("\\*\\*[a-zA-Z]+"));
        for (auto it = bold.globalMatch(text); it.hasNext();) {
            const QRegularExpressionMatch m = it.next();
            QFont f;
            f.setBold(true);
            QTextCharFormat format;
            format.setFontWeight(QFont::Bold);
            setFormat(int(m.capturedStart()), int(m.capturedLength()), format);
        }
        QTextCharFormat comment;
        comment.setForeground(QColor(Qt::gray));
        comment.setFontItalic(true);
        int start = previousBlockState() == 1 ? 0 : int(text.indexOf(QStringLiteral("/*")));
        setCurrentBlockState(0);
        while (start >= 0) {
            const qsizetype end = text.indexOf(QStringLiteral("*/"), start);
            if (end < 0) {
                setFormat(start, int(text.size()) - start, comment);
                setCurrentBlockState(1);
                break;
            }
            setFormat(start, int(end) + 2 - start, comment);
            start = int(text.indexOf(QStringLiteral("/*"), end + 2));
        }
        setCurrentBlockUserData(new Data(int(text.size())));
    }
};

QList<QTextLayout::FormatRange> formatsOf(const QTextDocument &doc, int block) {
    return doc.findBlockByNumber(block).layout()->formats();
}

bool hasRange(const QList<QTextLayout::FormatRange> &ranges, int start, int length, const QColor &color) {
    for (const QTextLayout::FormatRange &r : ranges)
        if (r.start == start && r.length == length && r.format.foreground().color() == color)
            return true;
    return false;
}

void testBlocksAndOptions() {
    QTextOption option;
    CHECK(option.flags() == QTextOption::Flags());
    option.setFlags(QTextOption::ShowTabsAndSpaces | QTextOption::ShowLineAndParagraphSeparators);
    CHECK(option.flags().testFlag(QTextOption::ShowTabsAndSpaces));
    CHECK(!option.flags().testFlag(QTextOption::SuppressColors));

    QTextDocument doc;
    QList<QList<int>> changes;
    QObject::connect(&doc, &QTextDocument::contentsChange,
                     [&changes](int p, int removed, int added) { changes.append({p, removed, added}); });
    doc.setPlainText(QStringLiteral("one\ntwo"));
    CHECK(!changes.isEmpty() && changes.last() == (QList<int>{0, 1, 8}));
    doc.markContentsDirty(2, 3);
    CHECK(changes.last() == (QList<int>{2, 3, 3}));

    QTextBlock block = doc.findBlockByNumber(1);
    CHECK(block.userState() == -1 && block.userData() == nullptr);
    block.setUserState(7);
    CHECK(doc.findBlockByNumber(1).userState() == 7);
    g_deleted = 0;
    auto *data = new Data(3);
    block.setUserData(data);
    CHECK(doc.findBlockByNumber(1).userData() == data);
    block.setUserData(new Data(4)); // the first goes
    CHECK(g_deleted == 1);
    doc.setPlainText(QStringLiteral("other")); // and the block's with the text
    CHECK(g_deleted == 2 && doc.firstBlock().userState() == -1);
}

void testHighlighter() {
    QTextDocument doc;
    doc.setPlainText(QStringLiteral("a 12 b\nx /* c\nstill\nend */ 3"));
    auto *h = new Highlighter(&doc);
    CHECK(h->document() == &doc && h->parent() == &doc);
    CHECK(h->calls == 0); // from the event loop
    QCoreApplication::processEvents();
    CHECK(h->calls == 4);
    CHECK(hasRange(formatsOf(doc, 0), 2, 2, Qt::green));
    CHECK(hasRange(formatsOf(doc, 1), 2, 4, Qt::gray));
    CHECK(hasRange(formatsOf(doc, 2), 0, 5, Qt::gray));
    CHECK(hasRange(formatsOf(doc, 3), 0, 6, Qt::gray) && hasRange(formatsOf(doc, 3), 7, 1, Qt::green));
    CHECK(h->previousStates == (QList<int>{-1, 0, 1, 1}));
    CHECK(doc.findBlockByNumber(1).userState() == 1 && doc.findBlockByNumber(3).userState() == 0);
    CHECK(static_cast<Data *>(doc.findBlockByNumber(2).userData())->value == 5);

    // A change of the text highlights again.
    h->calls = 0;
    doc.setPlainText(QStringLiteral("9"));
    CHECK(h->calls == 1 && hasRange(formatsOf(doc, 0), 0, 1, Qt::green));
    // rehighlightBlock() goes on while the state changes.
    doc.setPlainText(QStringLiteral("a\nb\nc"));
    h->calls = 0;
    h->rehighlightBlock(doc.findBlockByNumber(1));
    CHECK(h->calls == 1);
    // Without the document, its formats go.
    h->setDocument(nullptr);
    doc.setPlainText(QStringLiteral("5"));
    CHECK(formatsOf(doc, 0).isEmpty());
    delete h;

    // A highlighter made with a parent that is not a document works on none.
    QObject owner;
    Highlighter other(&owner);
    CHECK(other.document() == nullptr);
}

void testEditor() {
    QPlainTextEdit editor;
    editor.resize(400, 120);
    editor.setPlainText(QStringLiteral("**Bold x 42\nnext"));
    editor.show();
    QApplication::processEvents();
    // The bold run is measured in bold: the cursor after it is where a bold font puts it.
    QTextCursor cursor = editor.textCursor();
    cursor.setPosition(6);
    editor.setTextCursor(cursor);
    const int plainX = editor.cursorRect().x();
    auto *h = new Highlighter(editor.document());
    QApplication::processEvents();
    editor.setTextCursor(cursor);
    QFont bold = editor.font();
    bold.setWeight(QFont::Bold);
    const int boldWidth = QFontMetrics(bold).horizontalAdvance(QStringLiteral("**Bold"));
    const int normalWidth = editor.fontMetrics().horizontalAdvance(QStringLiteral("**Bold"));
    CHECK(editor.cursorRect().x() - plainX == boldWidth - normalWidth);

    // Typing highlights again: a new number is green.
    if (textIsDrawn()) {
        const auto greenPixels = [&editor] {
            const QImage image = editor.viewport()->grab().toImage();
            int n = 0;
            for (int y = 0; y < image.height(); ++y)
                for (int x = 0; x < image.width(); ++x) {
                    const QColor c = image.pixelColor(x, y);
                    if (c.green() > 150 && c.red() < 100 && c.blue() < 100)
                        ++n;
                }
            return n;
        };
        const int before = greenPixels();
        CHECK(before > 0);
        cursor.setPosition(int(editor.toPlainText().size()));
        editor.setTextCursor(cursor);
        editor.insertPlainText(QStringLiteral(" 777"));
        QApplication::processEvents();
        CHECK(greenPixels() > before);
        // Spaces and paragraph ends shown: more is drawn, and nothing moves.
        const QImage plain = editor.viewport()->grab().toImage();
        const int x = editor.cursorRect().x();
        QTextOption option = editor.document()->defaultTextOption();
        option.setFlags(QTextOption::ShowTabsAndSpaces | QTextOption::ShowLineAndParagraphSeparators);
        editor.document()->setDefaultTextOption(option);
        QApplication::processEvents();
        CHECK(editor.viewport()->grab().toImage() != plain);
        CHECK(editor.cursorRect().x() == x);
    }
    delete h;
}

// A QTextEdit with plain text draws the formats of the highlighter of its own document, also after typing.
void testTextEdit() {
    QTextEdit editor;
    editor.resize(400, 120);
    editor.setPlainText(QStringLiteral("x **Bold y"));
    editor.show();
    QApplication::processEvents();
    QTextCursor cursor = editor.textCursor();
    cursor.setPosition(8);
    editor.setTextCursor(cursor);
    const int plainX = editor.cursorRect().x();
    Highlighter h(editor.document());
    QApplication::processEvents();
    CHECK(h.calls == 1);
    QFont bold = editor.font();
    bold.setWeight(QFont::Bold);
    const int extra = QFontMetrics(bold).horizontalAdvance(QStringLiteral("**Bold")) -
                      editor.fontMetrics().horizontalAdvance(QStringLiteral("**Bold"));
    CHECK(extra > 0 || !textIsDrawn());
    CHECK(editor.cursorRect().x() - plainX == extra);
    // Typed text goes to the document and its highlighter when the editor is drawn.
    cursor.setPosition(0);
    editor.setTextCursor(cursor);
    editor.insertPlainText(QStringLiteral("**More "));
    editor.viewport()->grab();
    CHECK(h.calls >= 2);
    CHECK(editor.document()->toPlainText() == QStringLiteral("**More x **Bold y"));
    CHECK(!formatsOf(*editor.document(), 0).isEmpty());
}

} // namespace

int main(int argc, char **argv) {
    QApplication app(argc, argv);
    testBlocksAndOptions();
    testHighlighter();
    testEditor();
    testTextEdit();
    if (g_failures) {
        std::printf("%d failure(s)\n", g_failures);
        return 1;
    }
    std::printf("all syntax highlighter tests passed\n");
    return 0;
}
