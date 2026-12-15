// MIT License - see LICENSE
#pragma once

#include <QtCore/qobject.h>
#include <QtCore/qpointer.h>
#include <QtGui/qtextdocument.h>
#include <QtGui/qtextformat.h>

class QSyntaxHighlighter : public QObject {
    Q_OBJECT
public:
    explicit QSyntaxHighlighter(QObject *parent);
    explicit QSyntaxHighlighter(QTextDocument *parent);
    ~QSyntaxHighlighter() override;

    void setDocument(QTextDocument *document);
    QTextDocument *document() const;

public slots:
    void rehighlight();
    void rehighlightBlock(const QTextBlock &block);

protected:
    virtual void highlightBlock(const QString &text) = 0;

    void setFormat(int start, int count, const QTextCharFormat &format);
    void setFormat(int start, int count, const QColor &color);
    void setFormat(int start, int count, const QFont &font);
    QTextCharFormat format(int position) const;

    int previousBlockState() const;
    int currentBlockState() const;
    void setCurrentBlockState(int newState);

    void setCurrentBlockUserData(QTextBlockUserData *data);
    QTextBlockUserData *currentBlockUserData() const;

    QTextBlock currentBlock() const;

private:
    Q_DISABLE_COPY(QSyntaxHighlighter)
    void contentsChanged(int position, int removed, int added);
    // Highlights the block `block`; returns true if its state changed.
    bool highlight(const QTextBlock &block);

    QPointer<QTextDocument> m_document;
    QMetaObject::Connection m_connection;
    QTextBlock m_current;
    QList<QTextCharFormat> m_formats; // one per character of the current block
    bool m_busy = false;
    bool m_pending = false; // the first highlighting, queued by setDocument()
};
