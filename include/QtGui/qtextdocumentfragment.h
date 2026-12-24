// MIT License - see LICENSE
#pragma once

#include <QtCore/qstring.h>
#include <QtGui/qtextdocument.h>

#include <memory>

class QTextCursor;
class QTextDocument;

class QTextDocumentFragment {
public:
    QTextDocumentFragment();
    explicit QTextDocumentFragment(const QTextDocument *document);
    explicit QTextDocumentFragment(const QTextCursor &range);
    QTextDocumentFragment(const QTextDocumentFragment &other);
    QTextDocumentFragment &operator=(const QTextDocumentFragment &other);
    ~QTextDocumentFragment();

    bool isEmpty() const;
    QString toPlainText() const;
    QString toRawText() const;
    QString toHtml() const;
    QString toMarkdown(QTextDocument::MarkdownFeatures features = QTextDocument::MarkdownDialectGitHub) const;

    static QTextDocumentFragment fromPlainText(const QString &plainText);
    static QTextDocumentFragment fromHtml(const QString &html, const QTextDocument *resourceProvider = nullptr);
    static QTextDocumentFragment
    fromMarkdown(const QString &markdown,
                 QTextDocument::MarkdownFeatures features = QTextDocument::MarkdownDialectGitHub);

private:
    friend class QTextCursor;
    std::shared_ptr<const QTextDocument> m_document; // never changed once made, so the copies share it
};
