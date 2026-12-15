// MIT License - see LICENSE
#include <QtGui/qsyntaxhighlighter.h>

#include "qtextdocument_p.h"

/*!
    \class QSyntaxHighlighter
    \inmodule QtGui
    \since 6.0
    \brief The QSyntaxHighlighter class allows you to define syntax highlighting rules, and in addition you can use
    the class to query a document's current formatting or user data.

    Derive from it and reimplement highlightBlock(): it is called with the text of each block (a paragraph) of the
    document, and gives parts of it formats with setFormat(). The formats are drawn over the block's own by the
    editors that show the document, QPlainTextEdit and QTextEdit, and by QTextDocument::drawContents(); the text and
    its formats are not changed.

    \code
    class Markers : public QSyntaxHighlighter {
    public:
        using QSyntaxHighlighter::QSyntaxHighlighter;

    protected:
        void highlightBlock(const QString &text) override {
            static const QRegularExpression marker(QStringLiteral("%[0-9]+"));
            for (auto it = marker.globalMatch(text); it.hasNext();) {
                const QRegularExpressionMatch m = it.next();
                setFormat(int(m.capturedStart()), int(m.capturedLength()), QColor(Qt::darkGreen));
            }
        }
    };

    auto *editor = new QPlainTextEdit;
    new Markers(editor->document());
    \endcode

    A block can carry a state to the next one, for constructs that span blocks, such as comments: set it with
    setCurrentBlockState() and read the previous block's with previousBlockState(). When a block's state changes, the
    blocks after it are highlighted again until one keeps its state.

    \differences
    The document is highlighted again, from its first block, whenever its text changes; Qt highlights again only from
    the block that changed. The result is the same. Constructing a highlighter with an editor as the parent does not
    attach it to the editor's document: pass the document, or call setDocument().
    \enddifferences

    \sa QTextBlock::userState(), QTextBlockUserData
*/

/*!
    Constructs a highlighter with the given \a parent. If \a parent is a QTextDocument, the highlighter works on it.
*/
QSyntaxHighlighter::QSyntaxHighlighter(QObject *parent) : QObject(parent) {
    if (auto *document = qobject_cast<QTextDocument *>(parent))
        setDocument(document);
}

/*!
    Constructs a highlighter that works on the document \a parent, which is its parent too.
*/
QSyntaxHighlighter::QSyntaxHighlighter(QTextDocument *parent) : QObject(parent) { setDocument(parent); }

/*!
    Destroys the highlighter. The formats it gave stay until the text of the document changes.
*/
QSyntaxHighlighter::~QSyntaxHighlighter() { setDocument(nullptr); }

/*!
    Makes the highlighter work on \a document, and highlights it once control returns to the event loop; the document it worked on loses its formats.

    \sa document()
*/
void QSyntaxHighlighter::setDocument(QTextDocument *document) {
    if (m_document) {
        disconnect(m_connection);
        // The formats of this highlighter go.
        for (int i = 0; i < m_document->blockCount(); ++i)
            QtPrivate::setAdditionalFormats(m_document, i, {});
        m_busy = true;
        m_document->markContentsDirty(0, m_document->characterCount());
        m_busy = false;
    }
    m_document = document;
    if (!document)
        return;
    m_connection = connect(document, &QTextDocument::contentsChange, this, &QSyntaxHighlighter::contentsChanged);
    // From the event loop, as the constructor of a subclass has not run yet when this is called from ours.
    m_pending = true;
    QMetaObject::invokeMethod(
        this,
        [this] {
            if (m_pending)
                rehighlight();
        },
        Qt::QueuedConnection);
}

/*!
    Returns the document that the highlighter works on, or \c nullptr.

    \sa setDocument()
*/
QTextDocument *QSyntaxHighlighter::document() const { return m_document; }

void QSyntaxHighlighter::contentsChanged(int position, int removed, int added) {
    Q_UNUSED(position);
    Q_UNUSED(removed);
    Q_UNUSED(added);
    if (!m_busy)
        rehighlight();
}

/*!
    Highlights the whole document again, as after a change of the rules of highlightBlock().

    \sa rehighlightBlock()
*/
void QSyntaxHighlighter::rehighlight() {
    if (!m_document || m_busy)
        return;
    m_pending = false;
    m_busy = true;
    for (QTextBlock block = m_document->firstBlock(); block.isValid(); block = block.next())
        highlight(block);
    // The editors draw the new formats; the change this reports is this highlighter's own.
    m_document->markContentsDirty(0, m_document->characterCount());
    m_busy = false;
}

/*!
    Highlights \a block again, and the blocks after it as long as their state changes.

    \sa rehighlight()
*/
void QSyntaxHighlighter::rehighlightBlock(const QTextBlock &block) {
    if (!m_document || m_busy || !block.isValid() || block.document() != m_document)
        return;
    m_busy = true;
    QTextBlock b = block;
    const int from = b.position();
    int to = from + b.length();
    while (highlight(b) && b.next().isValid()) {
        b = b.next();
        to = b.position() + b.length();
    }
    m_document->markContentsDirty(from, to - from);
    m_busy = false;
}

bool QSyntaxHighlighter::highlight(const QTextBlock &block) {
    m_current = block;
    const QString text = block.text();
    m_formats = QList<QTextCharFormat>(text.size());
    const int before = block.userState();
    highlightBlock(text);
    // The runs of equal formats become the block's ranges.
    QList<QTextLayout::FormatRange> ranges;
    for (int i = 0; i < int(m_formats.size());) {
        int j = i + 1;
        while (j < int(m_formats.size()) && m_formats.at(j) == m_formats.at(i))
            ++j;
        if (m_formats.at(i).propertyCount() > 0)
            ranges.append({i, j - i, m_formats.at(i)});
        i = j;
    }
    QtPrivate::setAdditionalFormats(m_document, block.blockNumber(), ranges);
    m_current = QTextBlock();
    m_formats.clear();
    return block.userState() != before;
}

/*!
    Gives the characters of the current block from \a start on, \a count of them, the format \a format. Only
    highlightBlock() may call it; what lies outside the block is left out.

    \sa format()
*/
void QSyntaxHighlighter::setFormat(int start, int count, const QTextCharFormat &format) {
    const int size = int(m_formats.size());
    if (start < 0 || start >= size)
        return;
    const int end = std::min(size, start + std::max(0, count));
    for (int i = start; i < end; ++i)
        m_formats[i] = format;
}

/*!
    \overload

    Gives the characters the foreground \a color, from \a start on, \a count of them.
*/
void QSyntaxHighlighter::setFormat(int start, int count, const QColor &color) {
    QTextCharFormat format;
    format.setForeground(color);
    setFormat(start, count, format);
}

/*!
    \overload

    Gives the characters the font \a font, from \a start on, \a count of them.
*/
void QSyntaxHighlighter::setFormat(int start, int count, const QFont &font) {
    QTextCharFormat format;
    format.setFont(font);
    setFormat(start, count, format);
}

/*!
    Returns the format given so far to the character at \a position of the current block.

    \sa setFormat()
*/
QTextCharFormat QSyntaxHighlighter::format(int position) const {
    return position >= 0 && position < int(m_formats.size()) ? m_formats.at(position) : QTextCharFormat();
}

/*!
    Returns the state of the block before the current one, or -1 if it has none (or there is none).

    \sa currentBlockState(), setCurrentBlockState()
*/
int QSyntaxHighlighter::previousBlockState() const {
    return m_current.isValid() && m_current.previous().isValid() ? m_current.previous().userState() : -1;
}

/*!
    Returns the state of the current block, as it was before highlightBlock() was called for it: -1 at first.

    \sa setCurrentBlockState()
*/
int QSyntaxHighlighter::currentBlockState() const { return m_current.userState(); }

/*!
    Sets the state of the current block to \a newState, for the next block's previousBlockState().

    \sa currentBlockState()
*/
void QSyntaxHighlighter::setCurrentBlockState(int newState) { m_current.setUserState(newState); }

/*!
    Gives the current block \a data, which the block owns from then on.

    \sa currentBlockUserData(), QTextBlock::setUserData()
*/
void QSyntaxHighlighter::setCurrentBlockUserData(QTextBlockUserData *data) { m_current.setUserData(data); }

/*!
    Returns the data of the current block, or \c nullptr.

    \sa setCurrentBlockUserData()
*/
QTextBlockUserData *QSyntaxHighlighter::currentBlockUserData() const { return m_current.userData(); }

/*!
    Returns the block being highlighted; an invalid block outside highlightBlock().
*/
QTextBlock QSyntaxHighlighter::currentBlock() const { return m_current; }

/*!
    \fn void QSyntaxHighlighter::highlightBlock(const QString &text)

    Highlights \a text, the text of the current block (see currentBlock()), with setFormat(). Reimplement it.
*/

#include "moc_qsyntaxhighlighter.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
