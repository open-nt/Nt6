// MIT License - see LICENSE
#include <QtGui/qtextdocumentfragment.h>

#include <QtGui/qtextcursor.h>

#include "qtextdocument_p.h"

/*!
    \class QTextDocumentFragment
    \inmodule QtGui
    \since 6.0
    \brief The QTextDocumentFragment class is a piece of rich text, with its formats, that can be inserted into a
    QTextDocument.

    A fragment is a copy of a selection, from QTextCursor::selection(), or is made from plain text, HTML or
    Markdown. QTextCursor::insertFragment() inserts it, with its formats, its lists and its tables; it is how text
    is copied and pasted between documents.

    \code
    QTextCursor from(&source);
    from.select(QTextCursor::Document);
    QTextDocumentFragment copied = from.selection();
    QTextCursor to(&target);
    to.movePosition(QTextCursor::End);
    to.insertFragment(copied);
    \endcode

    A fragment does not change once it is made, so copies of it are cheap.

    \sa QTextCursor::insertFragment(), QTextCursor::selection()
*/

/*!
    Constructs an empty fragment.
*/
QTextDocumentFragment::QTextDocumentFragment() = default;

/*!
    Constructs a fragment with all the contents of \a document.
*/
QTextDocumentFragment::QTextDocumentFragment(const QTextDocument *document) {
    if (document)
        m_document = std::shared_ptr<const QTextDocument>(document->clone());
}

/*!
    Constructs a fragment with the selected text of \a range, as QTextCursor::selection() returns it.
*/
QTextDocumentFragment::QTextDocumentFragment(const QTextCursor &range) : QTextDocumentFragment(range.selection()) {}

/*!
    Constructs a copy of \a other.
*/
QTextDocumentFragment::QTextDocumentFragment(const QTextDocumentFragment &other) = default;

/*!
    Makes this fragment a copy of \a other, and returns it.
*/
QTextDocumentFragment &QTextDocumentFragment::operator=(const QTextDocumentFragment &other) = default;

/*!
    Destroys the fragment.
*/
QTextDocumentFragment::~QTextDocumentFragment() = default;

/*!
    Returns \c true if the fragment has no text.
*/
bool QTextDocumentFragment::isEmpty() const { return !m_document || m_document->isEmpty(); }

/*!
    Returns the text of the fragment without its formats, with a new line between its paragraphs.
*/
QString QTextDocumentFragment::toPlainText() const { return m_document ? m_document->toPlainText() : QString(); }

/*!
    Returns the text of the fragment as it is held, with U+2029 between its paragraphs.

    \sa QTextDocument::toRawText()
*/
QString QTextDocumentFragment::toRawText() const { return m_document ? m_document->toRawText() : QString(); }

/*!
    Returns the fragment as HTML.
*/
QString QTextDocumentFragment::toHtml() const { return m_document ? m_document->toHtml() : QString(); }

/*!
    Returns the fragment as Markdown of the dialect \a features.
*/
QString QTextDocumentFragment::toMarkdown(QTextDocument::MarkdownFeatures features) const {
    return m_document ? m_document->toMarkdown(features) : QString();
}

/*!
    Returns a fragment of the plain text \a plainText: a paragraph for each line, without formats.
*/
QTextDocumentFragment QTextDocumentFragment::fromPlainText(const QString &plainText) {
    auto document = std::make_shared<QTextDocument>();
    document->setPlainText(plainText);
    QTextDocumentFragment fragment;
    fragment.m_document = std::move(document);
    return fragment;
}

/*!
    Returns a fragment of the HTML \a html. With \a resourceProvider, the HTML is read with its default style sheet
    and the fragment takes its resources, such as images.
*/
QTextDocumentFragment QTextDocumentFragment::fromHtml(const QString &html, const QTextDocument *resourceProvider) {
    auto document = std::make_shared<QTextDocument>();
    if (resourceProvider) {
        document->setDefaultStyleSheet(resourceProvider->defaultStyleSheet());
        document->setDefaultFont(resourceProvider->defaultFont());
        QTextDocumentPrivate::get(document.get())->resources = QTextDocumentPrivate::get(resourceProvider)->resources;
    }
    document->setHtml(html);
    QTextDocumentFragment fragment;
    fragment.m_document = std::move(document);
    return fragment;
}

/*!
    Returns a fragment of the Markdown \a markdown, read with \a features.
*/
QTextDocumentFragment QTextDocumentFragment::fromMarkdown(const QString &markdown,
                                                          QTextDocument::MarkdownFeatures features) {
    auto document = std::make_shared<QTextDocument>();
    document->setMarkdown(markdown, features);
    QTextDocumentFragment fragment;
    fragment.m_document = std::move(document);
    return fragment;
}
