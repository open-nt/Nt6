// MIT License - see LICENSE
#pragma once

#include <QtCore/qstring.h>
#include <QtGui/qtextformat.h>
#include <QtGui/qtextobject.h>

class QTextBlock;

class QTextList : public QTextObject {
    Q_OBJECT
public:
    explicit QTextList(QTextDocument *doc);
    ~QTextList() override;

    int count() const;
    QTextBlock item(int i) const;
    int itemNumber(const QTextBlock &block) const;
    QString itemText(const QTextBlock &block) const;
    void removeItem(int i);
    void remove(const QTextBlock &block);
    void add(const QTextBlock &block);
    void setFormat(const QTextListFormat &format);
    QTextListFormat format() const { return QTextObject::format().toListFormat(); }

private:
    friend class QTextDocumentPrivate;
    int m_index = -1; // of the list in the lists of the document
};
