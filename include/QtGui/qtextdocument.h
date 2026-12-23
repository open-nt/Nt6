// MIT License - see LICENSE
#pragma once

#include <QtCore/qobject.h>
#include <QtCore/qrect.h>
#include <QtCore/qsize.h>
#include <QtCore/qstring.h>
#include <QtGui/qpalette.h>
#include <QtGui/qfont.h>
#include <QtGui/qtextformat.h>
#include <QtGui/qtextlayout.h>
#include <QtGui/qtextoption.h>

#include <QtCore/qurl.h>
#include <QtCore/qvariant.h>

#include <functional>
#include <memory>

class QPainter;
class QRegularExpression;
class QTextCursor;
class QTextDocument;
class QTextDocumentPrivate;
class QTextFrame;
class QTextList;

namespace Qt {
bool mightBeRichText(const QString &text);
QString convertFromPlainText(const QString &plain, WhiteSpaceMode mode = WhiteSpacePre);
} // namespace Qt

class QTextFragment {
public:
    /*!
        Constructs an invalid fragment. Valid fragments come from QTextBlock::iterator::fragment().
    */
    QTextFragment() = default;

    /*!
        Returns \c true if this is a fragment of a block of a document; otherwise returns \c false.
    */
    bool isValid() const { return m_document != nullptr && m_length > 0; }
    int position() const;
    /*!
        Returns the number of characters of the fragment.
    */
    int length() const { return m_length; }
    bool contains(int position) const;
    QTextCharFormat charFormat() const;
    /*!
        Returns -1: Nt keeps no collection of formats that an index could refer to.
    */
    int charFormatIndex() const { return -1; }
    QString text() const;

    /*!
        Returns \c true if \a a and \a b are the same fragment of the same block; otherwise returns \c false.
    */
    friend bool operator==(const QTextFragment &a, const QTextFragment &b) {
        return a.m_document == b.m_document && a.m_block == b.m_block && a.m_start == b.m_start &&
               a.m_length == b.m_length;
    }
    /*!
        Returns \c true if \a a and \a b are different fragments; otherwise returns \c false.
    */
    friend bool operator!=(const QTextFragment &a, const QTextFragment &b) { return !(a == b); }
    /*!
        Returns \c true if \a a comes before \a b in their document; otherwise returns \c false.
    */
    friend bool operator<(const QTextFragment &a, const QTextFragment &b) {
        return a.m_block < b.m_block || (a.m_block == b.m_block && a.m_start < b.m_start);
    }

private:
    friend class QTextBlock;
    QTextFragment(const QTextDocument *document, int block, int start, int length)
        : m_document(document), m_block(block), m_start(start), m_length(length) {}
    const QTextDocument *m_document = nullptr;
    int m_block = -1;
    int m_start = 0; // in the block
    int m_length = 0;
};

class QTextBlockUserData {
public:
    virtual ~QTextBlockUserData();
};

class QTextBlock {
public:
    class iterator {
    public:
        /*!
            Constructs an iterator that is at the end of no block.
        */
        iterator() = default;

        QTextFragment fragment() const;
        /*!
            Returns \c true if the iterator is past the last fragment of its block; otherwise returns \c false.
        */
        bool atEnd() const { return m_start >= m_size; }
        iterator &operator++();
        /*!
            Moves the iterator to the next fragment and returns what it was before.
        */
        iterator operator++(int) {
            iterator before = *this;
            ++*this;
            return before;
        }
        iterator &operator--();
        /*!
            Moves the iterator to the fragment before and returns what it was before.
        */
        iterator operator--(int) {
            iterator before = *this;
            --*this;
            return before;
        }
        /*!
            Returns \c true if \a a and \a b are at the same fragment of the same block; otherwise returns
            \c false.
        */
        friend bool operator==(const iterator &a, const iterator &b) {
            return a.m_document == b.m_document && a.m_block == b.m_block && a.m_start == b.m_start;
        }
        /*!
            Returns \c true if \a a and \a b are at different places; otherwise returns \c false.
        */
        friend bool operator!=(const iterator &a, const iterator &b) { return !(a == b); }

    private:
        friend class QTextBlock;
        iterator(const QTextDocument *document, int block, int start, int size)
            : m_document(document), m_block(block), m_start(start), m_size(size) {}
        const QTextDocument *m_document = nullptr;
        int m_block = -1;
        int m_start = 0; // the first character of the fragment, in the block
        int m_size = 0;  // the length of the text of the block
    };
    using Iterator = iterator;

    /*!
        Constructs an invalid block. Valid blocks come from a document.
    */
    QTextBlock() = default;

    bool isValid() const;
    bool isVisible() const { return isValid(); }
    QString text() const;
    int position() const;
    int length() const;
    bool contains(int position) const;
    int blockNumber() const { return m_index; }
    QTextBlockFormat blockFormat() const;
    QTextCharFormat charFormat() const;
    QList<QTextLayout::FormatRange> textFormats() const;
    QTextLayout *layout() const;
    int userState() const;
    void setUserState(int state);
    QTextList *textList() const;
    QTextBlockUserData *userData() const;
    void setUserData(QTextBlockUserData *data);
    const QTextDocument *document() const { return m_document; }
    QTextBlock next() const;
    QTextBlock previous() const;
    iterator begin() const;
    iterator end() const;

    /*!
        Returns \c true if \a a and \a b are the same block of the same
        document; otherwise returns \c false.
    */
    friend bool operator==(const QTextBlock &a, const QTextBlock &b) {
        return a.m_document == b.m_document && a.m_index == b.m_index;
    }
    /*!
        Returns \c true if \a a and \a b are different blocks; otherwise
        returns \c false.
    */
    friend bool operator!=(const QTextBlock &a, const QTextBlock &b) { return !(a == b); }

private:
    friend class QTextDocument;
    friend class QTextDocumentPrivate;
    friend class QAbstractTextDocumentLayout;
    friend class QTextCursor;
    friend class QTextList;
    QTextBlock(const QTextDocument *document, int index) : m_document(document), m_index(index) {}
    const QTextDocument *m_document = nullptr;
    int m_index = -1;
};

class QAbstractTextDocumentLayout {
public:
    struct Selection; // defined with QTextCursor, in qtextcursor.h
    struct PaintContext {
        int cursorPosition = -1;
        QPalette palette;
        QRectF clip;
        QList<Selection> selections;
    };

    void draw(QPainter *painter, const PaintContext &context);
    QString anchorAt(const QPointF &pos) const;
    QSizeF documentSize() const;
    QRectF blockBoundingRect(const QTextBlock &block) const;
    QTextDocument *document() const { return m_document; }

private:
    friend class QTextDocument;
    friend class QTextDocumentPrivate;
    explicit QAbstractTextDocumentLayout(QTextDocument *document) : m_document(document) {}
    QTextDocument *m_document;
};

class QTextDocument : public QObject {
    Q_OBJECT
    Q_PROPERTY(qreal textWidth READ textWidth WRITE setTextWidth)
    Q_PROPERTY(int blockCount READ blockCount)
    Q_PROPERTY(qreal documentMargin READ documentMargin WRITE setDocumentMargin)
    Q_PROPERTY(QUrl baseUrl READ baseUrl WRITE setBaseUrl)
    Q_PROPERTY(bool undoRedoEnabled READ isUndoRedoEnabled WRITE setUndoRedoEnabled)
    Q_PROPERTY(bool modified READ isModified WRITE setModified)
public:
    /*!
        \enum QTextDocument::MetaInformation

        What a document knows about itself.

        \value DocumentTitle The title of the document, from the \c title element of its HTML.
        \value DocumentUrl The URL that the document came from, for the application to set.
    */
    enum MetaInformation { DocumentTitle, DocumentUrl };

    /*!
        \enum QTextDocument::ResourceType
        \since 6.0

        The kinds of resources that a document loads with loadResource().

        \value UnknownResource Not known.
        \value HtmlResource HTML, such as a page of a QTextBrowser.
        \value ImageResource An image, which the document shows inline; see QTextImageFormat.
        \value StyleSheetResource A style sheet.
        \value MarkdownResource Markdown.
        \value UserResource The first number for resources of an application.
    */
    enum ResourceType {
        UnknownResource = 0,
        HtmlResource = 1,
        ImageResource = 2,
        StyleSheetResource = 3,
        MarkdownResource = 4,
        UserResource = 100
    };

    /*!
        \enum QTextDocument::FindFlag
        \since 6.0

        How text is looked for, by find() and QPlainTextEdit::find().

        \value FindBackward Towards the start of the document.
        \value FindCaseSensitively With the case of the letters as given.
        \value FindWholeWords Only as whole words.
    */
    enum FindFlag { FindBackward = 0x00001, FindCaseSensitively = 0x00002, FindWholeWords = 0x00004 };
    Q_DECLARE_FLAGS(FindFlags, FindFlag)

    /*!
        \enum QTextDocument::MarkdownFeature
        \since 6.0

        The dialects of Markdown.

        \value MarkdownNoHTML HTML in the Markdown is shown as text.
        \value MarkdownDialectCommonMark CommonMark.
        \value MarkdownDialectGitHub GitHub Flavored Markdown, with tables, strikethrough and task lists.
    */
    enum MarkdownFeature {
        MarkdownNoHTML = 0x0020 | 0x0040,
        MarkdownDialectCommonMark = 0,
        MarkdownDialectGitHub = 0x0004 | 0x0008 | 0x0400 | 0x0100 | 0x0200 | 0x0800 | 0x4000 | 0x100000
    };
    Q_DECLARE_FLAGS(MarkdownFeatures, MarkdownFeature)

    explicit QTextDocument(QObject *parent = nullptr);
    explicit QTextDocument(const QString &text, QObject *parent = nullptr);
    ~QTextDocument() override;

    bool isEmpty() const;
    virtual void clear();

    void setPlainText(const QString &text);
    QString toPlainText() const;
    void setHtml(const QString &html);
    QString toHtml() const;
    void setMarkdown(const QString &markdown, MarkdownFeatures features = MarkdownDialectGitHub);
    QString toMarkdown(MarkdownFeatures features = MarkdownDialectGitHub) const;
    QTextFrame *rootFrame() const;
    void setDefaultStyleSheet(const QString &sheet);
    QString defaultStyleSheet() const;

    void setMetaInformation(MetaInformation info, const QString &string);
    QString metaInformation(MetaInformation info) const;

    void setDefaultFont(const QFont &font);
    QFont defaultFont() const;
    void setDefaultTextOption(const QTextOption &option);
    QTextOption defaultTextOption() const;

    void setTextWidth(qreal width);
    qreal textWidth() const;
    qreal idealWidth() const;
    QSizeF size() const;
    qreal documentMargin() const;
    void setDocumentMargin(qreal margin);

    int blockCount() const;
    int lineCount() const;
    int characterCount() const;
    QChar characterAt(int pos) const;

    QTextBlock begin() const;
    QTextBlock end() const;
    QTextBlock firstBlock() const;
    QTextBlock lastBlock() const;
    QTextBlock findBlock(int pos) const;
    QTextBlock findBlockByNumber(int blockNumber) const;
    void markContentsDirty(int position, int length);

    void drawContents(QPainter *painter, const QRectF &rect = QRectF());
    QAbstractTextDocumentLayout *documentLayout() const;
    bool isModified() const { return m_modified; }

    QTextDocument *clone(QObject *parent = nullptr) const;
    QString toRawText() const;

    QTextCursor find(const QString &subString, int from = 0, FindFlags options = FindFlags()) const;
    QTextCursor find(const QString &subString, const QTextCursor &cursor, FindFlags options = FindFlags()) const;
    QTextCursor find(const QRegularExpression &expr, int from = 0, FindFlags options = FindFlags()) const;
    QTextCursor find(const QRegularExpression &expr, const QTextCursor &cursor,
                     FindFlags options = FindFlags()) const;

    void setUndoRedoEnabled(bool enable);
    bool isUndoRedoEnabled() const;
    bool isUndoAvailable() const;
    bool isRedoAvailable() const;
    int availableUndoSteps() const;
    int availableRedoSteps() const;
    void clearUndoRedoStacks();
    void undo(QTextCursor *cursor);
    void redo(QTextCursor *cursor);
    // A function that gives the resources of the document, such as its images, by their URL.
    using ResourceProvider = std::function<QVariant(const QUrl &)>;
    ResourceProvider resourceProvider() const { return m_resourceProvider; }
    void setResourceProvider(const ResourceProvider &provider);
    QVariant resource(int type, const QUrl &name) const;
    void addResource(int type, const QUrl &name, const QVariant &resource);
    QUrl baseUrl() const;
    void setBaseUrl(const QUrl &url);

protected:
    virtual QVariant loadResource(int type, const QUrl &name);

public slots:
    void setModified(bool m = true);
    void undo();
    void redo();

signals:
    /*!
        This signal is emitted when the contents of the document changed.
    */
    void contentsChanged() { emitSignal(&QTextDocument::contentsChanged); }
    /*!
        \since 6.0
        This signal is emitted when the document becomes modified or unmodified, with \a changed \c true for
        modified.
    */
    void modificationChanged(bool changed) { emitSignal(&QTextDocument::modificationChanged, changed); }
    /*!
        \since 6.0
        This signal is emitted when characters of the document change: from \a position, \a charsRemoved
        characters gave way to \a charsAdded others. markContentsDirty() emits it with the same count for both.

        \sa contentsChanged()
    */
    void contentsChange(int position, int charsRemoved, int charsAdded) {
        emitSignal(&QTextDocument::contentsChange, position, charsRemoved, charsAdded);
    }
    /*!
        \since 6.0
        This signal is emitted when undo() becomes possible, with \a available \c true, or impossible.
    */
    void undoAvailable(bool available) { emitSignal(&QTextDocument::undoAvailable, available); }
    /*!
        \since 6.0
        This signal is emitted when redo() becomes possible, with \a available \c true, or impossible.
    */
    void redoAvailable(bool available) { emitSignal(&QTextDocument::redoAvailable, available); }
    /*!
        \since 6.0
        This signal is emitted when a change adds a step to the undo history.
    */
    void undoCommandAdded() { emitSignal(&QTextDocument::undoCommandAdded); }

private:
    friend class QTextCursor;
    friend class QTextBlock;
    friend class QTextFragment;
    friend class QAbstractTextDocumentLayout;
    friend class QTextDocumentPrivate;
    std::unique_ptr<QTextDocumentPrivate> d;
    bool m_modified = false;
    ResourceProvider m_resourceProvider;
};
Q_DECLARE_OPERATORS_FOR_FLAGS(QTextDocument::FindFlags)
Q_DECLARE_OPERATORS_FOR_FLAGS(QTextDocument::MarkdownFeatures)
