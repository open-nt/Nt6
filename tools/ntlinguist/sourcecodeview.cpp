// MIT License - see LICENSE

#include "sourcecodeview.h"

#include <QtCore/qfile.h>
#include <QtGui/qtextdocument.h>
#include <QtGui/qtextformat.h>

namespace NtLinguistApp {

SourceCodeView::SourceCodeView(QWidget *parent) : QPlainTextEdit(parent) {
    setReadOnly(true);
    showNote(tr("Source code not available"));
}

void SourceCodeView::showNote(const QString &text) {
    m_loaded.clear();
    m_line = 0;
    setExtraSelections({});
    QFont f = font();
    f.setItalic(true);
    setFont(f);
    setPlainText(text);
}

void SourceCodeView::setSourceContext(const QString &fileName, int line) {
    m_fileName = fileName;
    setToolTip(fileName);
    if (fileName.isEmpty()) {
        showNote(tr("Source code not available"));
        return;
    }
    if (m_loaded != fileName) {
        QFile file(fileName);
        if (!file.open(QIODevice::ReadOnly)) {
            showNote(tr("File %1 not available").arg(fileName));
            return;
        }
        QFont f = font();
        f.setItalic(false);
        setFont(f);
        setPlainText(QString::fromUtf8(file.readAll()));
        m_loaded = fileName;
    }
    QTextBlock block = document()->findBlockByNumber(line - 1);
    if (!block.isValid())
        block = document()->firstBlock();
    m_line = block.blockNumber() + 1;
    QTextCursor cursor = textCursor();
    cursor.setPosition(block.position());
    setTextCursor(cursor);
    centerCursor();
    // The line in the highlight colour, a quarter strong over the background, across the view.
    ExtraSelection selection;
    QColor colour = palette().color(QPalette::Highlight);
    colour.setAlpha(64);
    selection.format.setBackground(colour);
    selection.format.setProperty(QTextFormat::FullWidthSelection, true);
    selection.cursor = cursor;
    setExtraSelections({selection});
}

} // namespace NtLinguistApp
