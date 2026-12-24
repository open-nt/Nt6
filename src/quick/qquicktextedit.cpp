// MIT License - see LICENSE
#include "qquicktextedit_p.h"

#include "qsgpainternode_p.h"
#include "qtextdocument_p.h"

#include <QtCore/qfile.h>
#include <QtCore/qfileinfo.h>
#include <QtCore/qmimedata.h>
#include <QtGui/qclipboard.h>
#include <QtGui/qevent.h>
#include <QtGui/qguiapplication.h>
#include <QtGui/qtextdocumentfragment.h>
#include <QtQuick/qquicktextdocument.h>

#include <algorithm>
#include <cmath>

namespace {

// The plain text of a selection, with a new line between its paragraphs.
QString plain(QString text) {
    text.replace(QChar(0x2029), QChar('\n'));
    text.replace(QChar(0x2028), QChar('\n'));
    return text;
}

bool isWordCharacter(QChar c) { return c.isLetterOrNumber() || c == QChar('_'); }

} // namespace

// ---------------------------------------------------------------------------------------------------------
// QQuickTextEdit

QQuickTextEdit::QQuickTextEdit(QQuickItem *parent) : QQuickItem(parent) {
    setFlag(ItemHasContents);
    setFlag(ItemAcceptsInputMethod);
    setAcceptedMouseButtons(Qt::LeftButton);
    setAcceptHoverEvents(true);
    setActiveFocusOnTab(true);
    setDocument(nullptr);
}

QQuickTextEdit::~QQuickTextEdit() {
    for (const QMetaObject::Connection &c : m_connections)
        disconnect(c);
}

void QQuickTextEdit::setDocument(QTextDocument *document) {
    for (const QMetaObject::Connection &c : m_connections)
        disconnect(c);
    m_connections.clear();
    QTextDocument *old = m_document;
    if (!document) {
        document = new QTextDocument(this);
        document->setDocumentMargin(0);
        document->setDefaultFont(m_font);
        QTextOption option = document->defaultTextOption();
        option.setAlignment(Qt::Alignment::fromInt(m_hAlign));
        option.setWrapMode(static_cast<QTextOption::WrapMode>(m_wrap));
        document->setDefaultTextOption(option);
    }
    m_document = document;
    if (old && old != document && old->parent() == this)
        old->deleteLater();
    m_cursor = QTextCursor(m_document);
    m_connections.append(connect(m_document, &QTextDocument::contentsChanged, this, [this] { documentChanged(); }));
    m_connections.append(connect(m_document, &QTextDocument::undoAvailable, this, [this](bool available) {
        if (m_canUndo != available) {
            m_canUndo = available;
            emit canUndoChanged();
        }
    }));
    m_connections.append(connect(m_document, &QTextDocument::redoAvailable, this, [this](bool available) {
        if (m_canRedo != available) {
            m_canRedo = available;
            emit canRedoChanged();
        }
    }));
    m_canUndo = m_document->isUndoAvailable();
    m_canRedo = m_document->isRedoAvailable();
    updateDocumentWidth();
    updateLayout();
    syncCursor();
    update();
    if (old && old != document) {
        emit textChanged();
        emit canUndoChanged();
        emit canRedoChanged();
    }
}

bool QQuickTextEdit::isRich(const QString &text) const {
    return m_format == RichText || m_format == StyledText || (m_format == AutoText && Qt::mightBeRichText(text));
}

QString QQuickTextEdit::text() const {
    if (m_format == MarkdownText)
        return m_document->toMarkdown();
    if (m_rich)
        return m_document->toHtml();
    return m_document->toPlainText();
}

void QQuickTextEdit::setText(const QString &text) {
    m_source = text;
    m_edited = false;
    m_rich = m_format != MarkdownText && isRich(text);
    m_settingText = true;
    if (m_format == MarkdownText)
        m_document->setMarkdown(text);
    else if (m_rich)
        m_document->setHtml(text);
    else
        m_document->setPlainText(text);
    m_settingText = false;
    m_cursor.setPosition(0);
    documentChanged();
    m_edited = false;
}

void QQuickTextEdit::loadContents(const QString &text, TextFormat format) {
    m_source = text;
    m_edited = false;
    m_rich = format == RichText || (format == AutoText && Qt::mightBeRichText(text));
    m_settingText = true;
    if (format == MarkdownText)
        m_document->setMarkdown(text);
    else if (m_rich)
        m_document->setHtml(text);
    else
        m_document->setPlainText(text);
    m_settingText = false;
    if (format == MarkdownText)
        m_rich = true;
    m_cursor.setPosition(0);
    documentChanged();
    m_edited = false;
}

void QQuickTextEdit::setTextFormat(TextFormat format) {
    if (m_format == format)
        return;
    const bool wasRich = m_rich;
    m_format = format;
    if (!m_edited) {
        // The text that was set is read again in the new format.
        setText(m_source);
    } else if (wasRich && format == PlainText) {
        const QString text = m_document->toPlainText();
        m_document->setPlainText(text);
        m_rich = false;
    } else {
        m_rich = format != PlainText;
    }
    emit textFormatChanged(m_format);
}

void QQuickTextEdit::setFont(const QFont &font) {
    if (m_font == font)
        return;
    m_font = font;
    m_document->setDefaultFont(font);
    updateLayout();
    update();
    emit fontChanged(font);
}

void QQuickTextEdit::setColor(const QColor &color) {
    if (m_color == color)
        return;
    m_color = color;
    update();
    emit colorChanged(color);
}

void QQuickTextEdit::setSelectionColor(const QColor &color) {
    if (m_selectionColor == color)
        return;
    m_selectionColor = color;
    update();
    emit selectionColorChanged(color);
}

void QQuickTextEdit::setSelectedTextColor(const QColor &color) {
    if (m_selectedTextColor == color)
        return;
    m_selectedTextColor = color;
    update();
    emit selectedTextColorChanged(color);
}

void QQuickTextEdit::setHAlign(HAlignment align) {
    if (m_hAlign == align)
        return;
    m_hAlign = align;
    QTextOption option = m_document->defaultTextOption();
    option.setAlignment(Qt::Alignment::fromInt(align));
    m_document->setDefaultTextOption(option);
    updateLayout();
    update();
    emit horizontalAlignmentChanged(align);
}

void QQuickTextEdit::setVAlign(VAlignment align) {
    if (m_vAlign == align)
        return;
    m_vAlign = align;
    update();
    emit verticalAlignmentChanged(align);
    emit cursorRectangleChanged();
}

void QQuickTextEdit::setWrapMode(WrapMode mode) {
    if (m_wrap == mode)
        return;
    m_wrap = mode;
    QTextOption option = m_document->defaultTextOption();
    option.setWrapMode(static_cast<QTextOption::WrapMode>(mode));
    m_document->setDefaultTextOption(option);
    updateDocumentWidth();
    updateLayout();
    update();
    emit wrapModeChanged();
}

int QQuickTextEdit::lineCount() const { return m_lineCount; }

int QQuickTextEdit::length() const { return m_document->characterCount() - 1; }

qreal QQuickTextEdit::contentWidth() const { return m_contentSize.width(); }

qreal QQuickTextEdit::contentHeight() const { return m_contentSize.height(); }

void QQuickTextEdit::setReadOnly(bool readOnly) {
    if (m_readOnly == readOnly)
        return;
    m_readOnly = readOnly;
    setFlag(ItemAcceptsInputMethod, !readOnly);
    update();
    emit readOnlyChanged(readOnly);
}

void QQuickTextEdit::setCursorVisible(bool visible) {
    if (m_cursorVisible == visible)
        return;
    m_cursorVisible = visible;
    update();
    emit cursorVisibleChanged(visible);
}

void QQuickTextEdit::setCursorPosition(int position) { moveCursor(position, false); }

QRectF QQuickTextEdit::cursorRectangle() const { return positionToRectangle(m_cursor.position()); }

QString QQuickTextEdit::selectedText() const { return plain(m_cursor.selectedText()); }

void QQuickTextEdit::setFocusOnPress(bool focusOnPress) {
    if (m_focusOnPress == focusOnPress)
        return;
    m_focusOnPress = focusOnPress;
    emit activeFocusOnPressChanged(focusOnPress);
}

void QQuickTextEdit::setPersistentSelection(bool persistent) {
    if (m_persistentSelection == persistent)
        return;
    m_persistentSelection = persistent;
    emit persistentSelectionChanged(persistent);
}

qreal QQuickTextEdit::textMargin() const { return m_document->documentMargin(); }

void QQuickTextEdit::setTextMargin(qreal margin) {
    if (qFuzzyCompare(m_document->documentMargin() + 1, margin + 1))
        return;
    m_document->setDocumentMargin(margin);
    updateLayout();
    update();
    emit textMarginChanged(margin);
}

void QQuickTextEdit::setSelectByMouse(bool select) {
    if (m_selectByMouse == select)
        return;
    m_selectByMouse = select;
    emit selectByMouseChanged(select);
}

void QQuickTextEdit::setSelectByKeyboard(bool select) {
    if (m_selectByKeyboard == select)
        return;
    m_selectByKeyboard = select;
    emit selectByKeyboardChanged(select);
}

void QQuickTextEdit::setMouseSelectionMode(SelectionMode mode) {
    if (m_mouseSelectionMode == mode)
        return;
    m_mouseSelectionMode = mode;
    emit mouseSelectionModeChanged(mode);
}

bool QQuickTextEdit::canPaste() const {
    const QClipboard *clipboard = QGuiApplication::clipboard();
    return !m_readOnly && clipboard && !clipboard->text().isEmpty();
}

bool QQuickTextEdit::canUndo() const { return m_canUndo; }

bool QQuickTextEdit::canRedo() const { return m_canRedo; }

QUrl QQuickTextEdit::baseUrl() const { return m_document->baseUrl(); }

void QQuickTextEdit::setBaseUrl(const QUrl &url) {
    if (m_document->baseUrl() == url)
        return;
    m_document->setBaseUrl(url);
    emit baseUrlChanged();
}

QQuickTextDocument *QQuickTextEdit::textDocument() {
    if (!m_textDocument)
        m_textDocument = new QQuickTextDocument(this);
    return m_textDocument;
}

void QQuickTextEdit::setPadding(qreal padding) {
    if (qFuzzyCompare(m_padding + 1, padding + 1))
        return;
    m_padding = padding;
    updateDocumentWidth();
    updateLayout();
    update();
    emit paddingChanged();
    if (m_leftPadding < 0)
        emit leftPaddingChanged();
    if (m_rightPadding < 0)
        emit rightPaddingChanged();
    if (m_topPadding < 0)
        emit topPaddingChanged();
    if (m_bottomPadding < 0)
        emit bottomPaddingChanged();
}

void QQuickTextEdit::setLeftPadding(qreal padding) {
    m_leftPadding = padding;
    updateDocumentWidth();
    updateLayout();
    update();
    emit leftPaddingChanged();
}

void QQuickTextEdit::setRightPadding(qreal padding) {
    m_rightPadding = padding;
    updateDocumentWidth();
    updateLayout();
    update();
    emit rightPaddingChanged();
}

void QQuickTextEdit::setTopPadding(qreal padding) {
    m_topPadding = padding;
    updateLayout();
    update();
    emit topPaddingChanged();
}

void QQuickTextEdit::setBottomPadding(qreal padding) {
    m_bottomPadding = padding;
    updateLayout();
    update();
    emit bottomPaddingChanged();
}

qreal QQuickTextEdit::tabStopDistance() const { return m_document->defaultTextOption().tabStopDistance(); }

void QQuickTextEdit::setTabStopDistance(qreal distance) {
    QTextOption option = m_document->defaultTextOption();
    if (qFuzzyCompare(option.tabStopDistance() + 1, distance + 1))
        return;
    option.setTabStopDistance(distance);
    m_document->setDefaultTextOption(option);
    updateLayout();
    update();
    emit tabStopDistanceChanged(distance);
}

void QQuickTextEdit::setOverwriteMode(bool overwrite) {
    if (m_overwrite == overwrite)
        return;
    m_overwrite = overwrite;
    emit overwriteModeChanged(overwrite);
}

// The editing.

void QQuickTextEdit::documentChanged() {
    if (!m_settingText)
        m_edited = true;
    updateLayout();
    update();
    emit textChanged();
    syncCursor();
}

void QQuickTextEdit::syncCursor() {
    const int position = m_cursor.position();
    const int start = m_cursor.selectionStart();
    const int end = m_cursor.selectionEnd();
    const QString selected = selectedText();
    const QRectF rect = cursorRectangle();
    if (position != m_lastPosition) {
        m_lastPosition = position;
        emit cursorPositionChanged();
    }
    if (start != m_lastStart) {
        m_lastStart = start;
        emit selectionStartChanged();
    }
    if (end != m_lastEnd) {
        m_lastEnd = end;
        emit selectionEndChanged();
    }
    if (selected != m_lastSelected) {
        m_lastSelected = selected;
        emit selectedTextChanged();
    }
    if (rect != m_lastCursorRect) {
        m_lastCursorRect = rect;
        emit cursorRectangleChanged();
    }
    update();
}

void QQuickTextEdit::moveCursor(int position, bool select) {
    m_cursor.setPosition(position, select ? QTextCursor::KeepAnchor : QTextCursor::MoveAnchor);
    syncCursor();
}

void QQuickTextEdit::move(QTextCursor::MoveOperation operation, bool select) {
    m_cursor.movePosition(operation, select ? QTextCursor::KeepAnchor : QTextCursor::MoveAnchor);
    syncCursor();
}

void QQuickTextEdit::insertText(const QString &text, bool edited) {
    if (m_overwrite && !m_cursor.hasSelection() && !m_cursor.atBlockEnd() && !text.isEmpty())
        m_cursor.movePosition(QTextCursor::NextCharacter, QTextCursor::KeepAnchor);
    m_cursor.insertText(text);
    if (edited)
        emit textEdited();
    syncCursor();
}

void QQuickTextEdit::updateDocumentWidth() {
    const qreal available = width() - leftPadding() - rightPadding();
    // The text is laid out for the width of the item, which aligns it, and wraps it if the wrap mode does.
    m_document->setTextWidth(width() > 0 ? std::max<qreal>(1, available) : -1);
}

void QQuickTextEdit::updateLayout() {
    const QSizeF laidOut = m_document->size();
    const QSizeF content(m_document->idealWidth(), laidOut.height());
    setImplicitSize(content.width() + leftPadding() + rightPadding(),
                    content.height() + topPadding() + bottomPadding());
    if (content != m_contentSize) {
        m_contentSize = content;
        emit contentSizeChanged();
    }
    const int lines = std::max(1, m_document->lineCount());
    if (lines != m_lineCount) {
        m_lineCount = lines;
        emit lineCountChanged();
    }
}

QPointF QQuickTextEdit::textOffset() const {
    qreal y = topPadding();
    const qreal room = height() - topPadding() - bottomPadding() - m_contentSize.height();
    if (room > 0 && m_vAlign == AlignVCenter)
        y += room / 2;
    else if (room > 0 && m_vAlign == AlignBottom)
        y += room;
    return QPointF(leftPadding(), y);
}

int QQuickTextEdit::verticalMove(int position, int lines) const {
    return QtPrivate::verticalMove(m_document, position, lines);
}

int QQuickTextEdit::lineEdge(int position, bool end) const { return QtPrivate::lineEdge(m_document, position, end); }

void QQuickTextEdit::setHoveredLink(const QString &link) {
    if (link == m_hoveredLink)
        return;
    m_hoveredLink = link;
    emit linkHovered(link);
}

QVariant QQuickTextEdit::inputMethodQuery(Qt::InputMethodQuery query) const {
    const QTextBlock block = m_cursor.block();
    switch (query) {
    case Qt::ImEnabled:
        return !m_readOnly && isEnabled();
    case Qt::ImCursorPosition:
        return m_cursor.position() - block.position();
    case Qt::ImSurroundingText:
        return block.text();
    case Qt::ImCurrentSelection:
        return selectedText();
    case Qt::ImAnchorPosition:
        return m_cursor.anchor() - block.position();
    case Qt::ImCursorRectangle:
        return cursorRectangle();
    case Qt::ImHints:
        return int(Qt::ImhMultiLine);
    default:
        return QQuickItem::inputMethodQuery(query);
    }
}

void QQuickTextEdit::selectAll() {
    m_cursor.select(QTextCursor::Document);
    syncCursor();
}

void QQuickTextEdit::selectWord() {
    m_cursor.select(QTextCursor::WordUnderCursor);
    syncCursor();
}

void QQuickTextEdit::select(int start, int end) {
    m_cursor.setPosition(start);
    m_cursor.setPosition(end, QTextCursor::KeepAnchor);
    syncCursor();
}

void QQuickTextEdit::deselect() {
    m_cursor.clearSelection();
    syncCursor();
}

bool QQuickTextEdit::isRightToLeft(int start, int end) const { return getText(start, end).isRightToLeft(); }

int QQuickTextEdit::positionAt(qreal x, qreal y) const {
    return QtPrivate::hitTest(m_document, QPointF(x, y) - textOffset());
}

QRectF QQuickTextEdit::positionToRectangle(int position) const {
    return QtPrivate::cursorRect(m_document, position).translated(textOffset());
}

void QQuickTextEdit::moveCursorSelection(int position, SelectionMode mode) {
    const int anchor = m_cursor.anchor();
    if (mode == SelectWords) {
        // Whole words at both ends, the anchor's word kept.
        const QString text = m_document->toRawText();
        const int size = static_cast<int>(text.size());
        position = std::clamp(position, 0, size);
        int a = anchor, p = position;
        if (p < a) {
            while (a < size && isWordCharacter(text.at(a)))
                ++a;
            while (p > 0 && isWordCharacter(text.at(p - 1)))
                --p;
        } else {
            while (a > 0 && isWordCharacter(text.at(a - 1)))
                --a;
            while (p < size && isWordCharacter(text.at(p)))
                ++p;
        }
        m_cursor.setPosition(a);
        m_cursor.setPosition(p, QTextCursor::KeepAnchor);
    } else {
        m_cursor.setPosition(position, QTextCursor::KeepAnchor);
    }
    syncCursor();
}

void QQuickTextEdit::cut() {
    if (m_readOnly || !m_cursor.hasSelection())
        return;
    copy();
    m_cursor.removeSelectedText();
    emit textEdited();
    syncCursor();
}

void QQuickTextEdit::copy() {
    if (!m_cursor.hasSelection())
        return;
    QClipboard *clipboard = QGuiApplication::clipboard();
    if (!clipboard)
        return;
    if (m_rich) {
        auto *data = new QMimeData;
        data->setText(selectedText());
        data->setHtml(m_cursor.selection().toHtml());
        clipboard->setMimeData(data);
    } else {
        clipboard->setText(selectedText());
    }
    emit canPasteChanged();
}

void QQuickTextEdit::paste() {
    if (m_readOnly)
        return;
    const QClipboard *clipboard = QGuiApplication::clipboard();
    if (!clipboard)
        return;
    const QMimeData *data = clipboard->mimeData();
    if (m_rich && data && data->hasHtml())
        m_cursor.insertFragment(QTextDocumentFragment::fromHtml(data->html(), m_document));
    else
        m_cursor.insertText(clipboard->text());
    emit textEdited();
    syncCursor();
}

void QQuickTextEdit::undo() {
    m_document->undo(&m_cursor);
    syncCursor();
}

void QQuickTextEdit::redo() {
    m_document->redo(&m_cursor);
    syncCursor();
}

void QQuickTextEdit::insert(int position, const QString &text) {
    QTextCursor cursor(m_document);
    cursor.setPosition(position);
    if (m_format == MarkdownText)
        cursor.insertMarkdown(text);
    else if (m_rich && Qt::mightBeRichText(text))
        cursor.insertHtml(text);
    else
        cursor.insertText(text);
    syncCursor();
}

void QQuickTextEdit::remove(int start, int end) {
    QTextCursor cursor(m_document);
    cursor.setPosition(start);
    cursor.setPosition(end, QTextCursor::KeepAnchor);
    cursor.removeSelectedText();
    syncCursor();
}

QString QQuickTextEdit::getText(int start, int end) const {
    QTextCursor cursor(m_document);
    cursor.setPosition(start);
    cursor.setPosition(end, QTextCursor::KeepAnchor);
    return plain(cursor.selectedText());
}

QString QQuickTextEdit::getFormattedText(int start, int end) const {
    QTextCursor cursor(m_document);
    cursor.setPosition(start);
    cursor.setPosition(end, QTextCursor::KeepAnchor);
    if (m_format == MarkdownText)
        return cursor.selection().toMarkdown();
    if (m_rich)
        return cursor.selection().toHtml();
    return plain(cursor.selectedText());
}

void QQuickTextEdit::append(const QString &text) {
    QTextCursor cursor(m_document);
    cursor.movePosition(QTextCursor::End);
    cursor.beginEditBlock();
    if (!m_document->isEmpty())
        cursor.insertBlock();
    if (m_format == MarkdownText)
        cursor.insertMarkdown(text);
    else if (m_rich && Qt::mightBeRichText(text))
        cursor.insertHtml(text);
    else
        cursor.insertText(text);
    cursor.endEditBlock();
    syncCursor();
}

void QQuickTextEdit::clear() {
    m_document->clear();
    m_cursor.setPosition(0);
    documentChanged();
}

QString QQuickTextEdit::linkAt(qreal x, qreal y) const {
    return m_document->documentLayout()->anchorAt(QPointF(x, y) - textOffset());
}

// Events.

void QQuickTextEdit::keyPressEvent(QKeyEvent *event) {
    const bool shift = (event->modifiers() & Qt::ShiftModifier) && m_selectByKeyboard;
    const bool control = event->modifiers() & (Qt::ControlModifier | Qt::MetaModifier);
    switch (event->key()) {
    case Qt::Key_Left:
        if (!shift && m_cursor.hasSelection())
            moveCursor(m_cursor.selectionStart(), false);
        else
            move(control ? QTextCursor::PreviousWord : QTextCursor::PreviousCharacter, shift);
        break;
    case Qt::Key_Right:
        if (!shift && m_cursor.hasSelection())
            moveCursor(m_cursor.selectionEnd(), false);
        else
            move(control ? QTextCursor::NextWord : QTextCursor::NextCharacter, shift);
        break;
    case Qt::Key_Up:
        moveCursor(verticalMove(m_cursor.position(), -1), shift);
        break;
    case Qt::Key_Down:
        moveCursor(verticalMove(m_cursor.position(), 1), shift);
        break;
    case Qt::Key_PageUp:
    case Qt::Key_PageDown: {
        const qreal line = std::max<qreal>(1, QtPrivate::cursorRect(m_document, m_cursor.position()).height());
        const int lines = std::max(1, static_cast<int>(height() / line));
        moveCursor(verticalMove(m_cursor.position(), event->key() == Qt::Key_PageUp ? -lines : lines), shift);
        break;
    }
    case Qt::Key_Home:
        if (control)
            move(QTextCursor::Start, shift);
        else
            moveCursor(lineEdge(m_cursor.position(), false), shift);
        break;
    case Qt::Key_End:
        if (control)
            move(QTextCursor::End, shift);
        else
            moveCursor(lineEdge(m_cursor.position(), true), shift);
        break;
    case Qt::Key_Backspace:
        if (m_readOnly)
            break;
        if (control && !m_cursor.hasSelection())
            m_cursor.movePosition(QTextCursor::PreviousWord, QTextCursor::KeepAnchor);
        m_cursor.deletePreviousChar();
        emit textEdited();
        syncCursor();
        break;
    case Qt::Key_Delete:
        if (m_readOnly)
            break;
        if (control && !m_cursor.hasSelection())
            m_cursor.movePosition(QTextCursor::NextWord, QTextCursor::KeepAnchor);
        m_cursor.deleteChar();
        emit textEdited();
        syncCursor();
        break;
    case Qt::Key_Return:
    case Qt::Key_Enter:
        if (m_readOnly) {
            event->ignore();
            return;
        }
        m_cursor.insertBlock();
        emit textEdited();
        syncCursor();
        break;
    case Qt::Key_Insert:
        if (event->modifiers() == Qt::NoModifier)
            setOverwriteMode(!m_overwrite);
        else if (control)
            copy();
        else if (event->modifiers() & Qt::ShiftModifier)
            paste();
        break;
    case Qt::Key_Tab:
        if (m_readOnly || event->modifiers() != Qt::NoModifier) {
            event->ignore();
            return;
        }
        insertText(QStringLiteral("\t"), true);
        break;
    default:
        if (control && event->key() == Qt::Key_A) {
            selectAll();
        } else if (control && event->key() == Qt::Key_C) {
            copy();
        } else if (control && event->key() == Qt::Key_X) {
            cut();
        } else if (control && event->key() == Qt::Key_V) {
            paste();
        } else if (control && event->key() == Qt::Key_Z && !m_readOnly) {
            if (event->modifiers() & Qt::ShiftModifier)
                redo();
            else
                undo();
        } else if (control && event->key() == Qt::Key_Y && !m_readOnly) {
            redo();
        } else if (!m_readOnly && !control && !event->text().isEmpty() && event->text().at(0).isPrint()) {
            insertText(event->text(), true);
        } else {
            event->ignore();
            return;
        }
        break;
    }
    event->accept();
}

void QQuickTextEdit::inputMethodEvent(QInputMethodEvent *event) {
    if (m_readOnly) {
        event->ignore();
        return;
    }
    if (event->replacementLength() > 0) {
        const int start = m_cursor.position() + event->replacementStart();
        m_cursor.setPosition(start);
        m_cursor.setPosition(start + event->replacementLength(), QTextCursor::KeepAnchor);
    }
    if (!event->commitString().isEmpty() || event->replacementLength() > 0)
        insertText(event->commitString(), true);
    if (event->preeditString() != m_preedit) {
        const bool composing = isInputMethodComposing();
        m_preedit = event->preeditString();
        update();
        emit preeditTextChanged();
        if (composing != isInputMethodComposing())
            emit inputMethodComposingChanged();
    }
    event->accept();
}

void QQuickTextEdit::mousePressEvent(QMouseEvent *event) {
    if (m_focusOnPress)
        forceActiveFocus(Qt::MouseFocusReason);
    const QPointF p = event->position();
    m_pressedLink = linkAt(p.x(), p.y());
    moveCursor(positionAt(p.x(), p.y()), (event->modifiers() & Qt::ShiftModifier) && m_selectByMouse);
    m_selecting = m_selectByMouse;
    event->accept();
}

void QQuickTextEdit::mouseMoveEvent(QMouseEvent *event) {
    if (m_selecting)
        moveCursorSelection(positionAt(event->position().x(), event->position().y()), m_mouseSelectionMode);
    event->accept();
}

void QQuickTextEdit::mouseReleaseEvent(QMouseEvent *event) {
    m_selecting = false;
    const QPointF p = event->position();
    if (!m_pressedLink.isEmpty() && !m_cursor.hasSelection() && linkAt(p.x(), p.y()) == m_pressedLink)
        emit linkActivated(m_pressedLink);
    m_pressedLink.clear();
    event->accept();
}

void QQuickTextEdit::mouseDoubleClickEvent(QMouseEvent *event) {
    if (m_selectByMouse)
        selectWord();
    event->accept();
}

void QQuickTextEdit::hoverMoveEvent(QHoverEvent *event) {
    setHoveredLink(linkAt(event->position().x(), event->position().y()));
    QQuickItem::hoverMoveEvent(event);
}

void QQuickTextEdit::hoverLeaveEvent(QHoverEvent *event) {
    setHoveredLink(QString());
    QQuickItem::hoverLeaveEvent(event);
}

void QQuickTextEdit::focusInEvent(QFocusEvent *event) {
    setCursorVisible(true);
    QQuickItem::focusInEvent(event);
}

void QQuickTextEdit::focusOutEvent(QFocusEvent *event) {
    setCursorVisible(false);
    if (!m_persistentSelection && m_cursor.hasSelection())
        deselect();
    emit editingFinished();
    QQuickItem::focusOutEvent(event);
}

void QQuickTextEdit::geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) {
    QQuickItem::geometryChange(newGeometry, oldGeometry);
    if (!qFuzzyCompare(newGeometry.width() + 1, oldGeometry.width() + 1)) {
        updateDocumentWidth();
        updateLayout();
    }
    syncCursor();
    update();
}

QSGNode *QQuickTextEdit::updatePaintNode(QSGNode *oldNode, UpdatePaintNodeData *) {
    auto *node = static_cast<QtQuickPrivate::FunctionNode *>(oldNode);
    if (!node)
        node = new QtQuickPrivate::FunctionNode(nullptr);
    const QPointer<QTextDocument> document = m_document;
    const QPointF offset = textOffset();
    const QColor color = m_color;
    const QColor selectionColor = m_selectionColor;
    const QColor selectedTextColor = m_selectedTextColor;
    const bool showCursor = m_cursorVisible && hasActiveFocus() && !m_readOnly;
    const int cursorPosition = showCursor && m_preedit.isEmpty() ? m_cursor.position() : -1;
    const QTextCursor selection = m_cursor.hasSelection() ? m_cursor : QTextCursor();
    const QString preedit = m_preedit;
    const QRectF caret = cursorRectangle();
    const QFont font = m_font;
    node->setFunction([=](QPainter *p) {
        if (!document)
            return;
        p->save();
        p->translate(offset);
        QAbstractTextDocumentLayout::PaintContext context;
        context.palette.setColor(QPalette::Text, color);
        context.cursorPosition = cursorPosition;
        if (!selection.isNull()) {
            QAbstractTextDocumentLayout::Selection chosen;
            chosen.cursor = selection;
            chosen.format.setBackground(selectionColor);
            chosen.format.setForeground(selectedTextColor);
            context.selections.append(chosen);
        }
        document->documentLayout()->draw(p, context);
        p->restore();
        if (!preedit.isEmpty()) {
            // The text being composed, underlined, at the cursor.
            p->save();
            p->setFont(font);
            p->setPen(color);
            const QFontMetricsF metrics(font);
            const qreal baseline = caret.top() + metrics.ascent();
            const qreal width = metrics.horizontalAdvance(preedit);
            p->drawText(QPointF(caret.left(), baseline), preedit);
            p->drawLine(QPointF(caret.left(), baseline + 2), QPointF(caret.left() + width, baseline + 2));
            p->restore();
        }
    });
    return node;
}

// ---------------------------------------------------------------------------------------------------------
// QQuickTextDocument

/*!
    \class QQuickTextDocument
    \inmodule QtQuick
    \since 6.0
    \brief The QQuickTextDocument class gives access to the QTextDocument of a TextEdit.

    The \c textDocument property of a TextEdit is a QQuickTextDocument. In C++, textDocument() returns the
    QTextDocument that the editor shows, which a QSyntaxHighlighter can color or a QTextCursor can edit with
    formats, lists and tables:

    \code
    auto *edit = window->findChild<QQuickItem *>("editor");
    auto *document = edit->property("textDocument").value<QQuickTextDocument *>();
    new MyHighlighter(document->textDocument());
    \endcode

    In QML, \c source loads a file into the editor, and save() writes it back: HTML for \c .html and \c .htm,
    Markdown for \c .md, and otherwise the text format of the TextEdit.

    \code
    TextEdit {
        id: editor
        textFormat: TextEdit.RichText
        textDocument.source: "notes.html"
        Keys.onPressed: (event) => {
            if (event.key === Qt.Key_S && (event.modifiers & Qt.ControlModifier))
                editor.textDocument.save()
        }
    }
    \endcode

    \differences
    Only local files and resources are read, and only local files are written; a remote URL ends with the status
    NonLocalFileError. The file is read and written at once, so the status goes through Loading and Saving without
    stopping there.
    \enddifferences

    \sa QTextDocument
*/

/*!
    \enum QQuickTextDocument::Status

    How loading and saving went.

    \value Null No file was loaded or saved.
    \value Loading The file is being read.
    \value Loaded The file was read.
    \value Saving The file is being written.
    \value Saved The file was written.
    \value ReadError The file could not be read; errorString() says why.
    \value WriteError The file could not be written; errorString() says why.
    \value NonLocalFileError The URL is not that of a local file or a resource.
*/

/*!
    Constructs the text document of \a parent, which is a TextEdit.
*/
QQuickTextDocument::QQuickTextDocument(QQuickItem *parent) : QObject(parent), m_item(parent) {
    if (auto *edit = qobject_cast<QQuickTextEdit *>(parent))
        watch(edit->document());
}

/*!
    Destroys the object. The QTextDocument stays with its editor.
*/
QQuickTextDocument::~QQuickTextDocument() = default;

void QQuickTextDocument::watch(QTextDocument *document) {
    if (m_modifiedConnection)
        disconnect(m_modifiedConnection);
    m_document = document;
    if (document)
        m_modifiedConnection =
            connect(document, &QTextDocument::modificationChanged, this, [this](bool) { emit modifiedChanged(); });
}

/*!
    Returns the document that the TextEdit shows.
*/
QTextDocument *QQuickTextDocument::textDocument() const { return m_document; }

/*!
    Makes the TextEdit show \a document, which stays the caller's; a null \a document gives the editor a new one of
    its own.
*/
void QQuickTextDocument::setTextDocument(QTextDocument *document) {
    if (document == m_document && document)
        return;
    if (auto *edit = qobject_cast<QQuickTextEdit *>(m_item.data())) {
        edit->setDocument(document);
        watch(edit->document());
    } else {
        watch(document);
    }
    emit textDocumentChanged();
    emit modifiedChanged();
}

/*!
    Makes \a url the source, and reads the file into the TextEdit: as HTML for \c .html and \c .htm, as Markdown
    for \c .md and \c .markdown, and otherwise in the text format of the TextEdit, as its text is. The document is
    unmodified afterwards; status() says how the reading went.
*/
void QQuickTextDocument::setSource(const QUrl &url) {
    if (url == m_source && m_status == Status::Loaded)
        return;
    m_source = url;
    emit sourceChanged();
    QString path;
    if (url.scheme().isEmpty())
        path = url.path();
    else if (url.isLocalFile())
        path = url.toLocalFile();
    else if (url.scheme() == QLatin1String("qrc"))
        path = QLatin1Char(':') + url.path();
    if (path.isEmpty()) {
        setStatus(url.isEmpty() ? Status::Null : Status::NonLocalFileError,
                  url.isEmpty() ? QString() : QStringLiteral("only local files and resources can be read"));
        return;
    }
    setStatus(Status::Loading);
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        setStatus(Status::ReadError, QStringLiteral("cannot open \"%1\": %2").arg(path, file.errorString()));
        return;
    }
    const QString text = QString::fromUtf8(file.readAll());
    const QString suffix = QFileInfo(path).suffix().toLower();
    auto *edit = qobject_cast<QQuickTextEdit *>(m_item.data());
    QQuickTextEdit::TextFormat format = edit ? edit->textFormat() : QQuickTextEdit::AutoText;
    if (suffix == QLatin1String("html") || suffix == QLatin1String("htm"))
        format = QQuickTextEdit::RichText;
    else if (suffix == QLatin1String("md") || suffix == QLatin1String("markdown"))
        format = QQuickTextEdit::MarkdownText;
    if (edit) {
        edit->loadContents(text, format);
    } else if (m_document) {
        if (format == QQuickTextEdit::MarkdownText)
            m_document->setMarkdown(text);
        else if (format == QQuickTextEdit::RichText ||
                 (format == QQuickTextEdit::AutoText && Qt::mightBeRichText(text)))
            m_document->setHtml(text);
        else
            m_document->setPlainText(text);
    }
    if (m_document)
        m_document->setModified(false);
    setStatus(Status::Loaded);
}

/*!
    Returns \c true if the document was changed since it was loaded or saved.
*/
bool QQuickTextDocument::isModified() const { return m_document && m_document->isModified(); }

/*!
    Marks the document as changed if \a modified is \c true, and as saved otherwise.
*/
void QQuickTextDocument::setModified(bool modified) {
    if (m_document)
        m_document->setModified(modified);
}

void QQuickTextDocument::setStatus(Status status, const QString &error) {
    if (error != m_errorString) {
        m_errorString = error;
        emit errorStringChanged();
    }
    if (status != m_status) {
        m_status = status;
        emit statusChanged();
    }
}

/*!
    Writes the document to the file of source.
*/
void QQuickTextDocument::save() { saveAs(m_source); }

/*!
    Writes the document to the local file \a url, which becomes the source: HTML for \c .html and \c .htm,
    Markdown for \c .md and \c .markdown, and otherwise in the text format of the TextEdit. The document is
    unmodified afterwards.
*/
void QQuickTextDocument::saveAs(const QUrl &url) {
    if (!m_document)
        return;
    QString path;
    if (url.scheme().isEmpty())
        path = url.path();
    else if (url.isLocalFile())
        path = url.toLocalFile();
    if (path.isEmpty()) {
        setStatus(Status::NonLocalFileError, QStringLiteral("only local files can be written"));
        return;
    }
    const QString suffix = QFileInfo(path).suffix().toLower();
    const auto *edit = qobject_cast<QQuickTextEdit *>(m_item.data());
    QString contents;
    if (suffix == QLatin1String("html") || suffix == QLatin1String("htm"))
        contents = m_document->toHtml();
    else if (suffix == QLatin1String("md") || suffix == QLatin1String("markdown"))
        contents = m_document->toMarkdown();
    else
        contents = edit ? edit->text() : m_document->toPlainText();
    setStatus(Status::Saving);
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate) || file.write(contents.toUtf8()) < 0) {
        setStatus(Status::WriteError, QStringLiteral("cannot write \"%1\": %2").arg(path, file.errorString()));
        return;
    }
    file.close();
    m_document->setModified(false);
    if (url != m_source) {
        m_source = url;
        emit sourceChanged();
    }
    setStatus(Status::Saved);
}

/*!
    \fn QUrl QQuickTextDocument::source() const

    Returns the file that the document was loaded from or saved to.
*/

/*!
    \fn QQuickTextDocument::Status QQuickTextDocument::status() const

    Returns how the last loading or saving went.
*/

/*!
    \fn QString QQuickTextDocument::errorString() const

    Returns why the last loading or saving failed, or an empty string.
*/

/*!
    \fn void QQuickTextDocument::textDocumentChanged()

    This signal is emitted when the TextEdit shows another document.
*/

/*!
    \fn void QQuickTextDocument::sourceChanged()

    This signal is emitted when the source changes.
*/

/*!
    \fn void QQuickTextDocument::modifiedChanged()

    This signal is emitted when the document becomes modified, or unmodified.
*/

/*!
    \fn void QQuickTextDocument::statusChanged()

    This signal is emitted when the status changes.
*/

/*!
    \fn void QQuickTextDocument::errorStringChanged()

    This signal is emitted when the error string changes.
*/

#include "moc_qquicktextdocument.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
#include "moc_qquicktextedit_p.cpp"   // NOLINT(bugprone-suspicious-include): generated by ntmoc
