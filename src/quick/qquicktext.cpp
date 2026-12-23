// MIT License - see LICENSE
#include "qquicktext_p.h"

#include "qquickwindow_p.h"
#include "qsgpainternode_p.h"

#include <QtGui/qclipboard.h>
#include <QtGui/qevent.h>
#include <QtGui/qfontmetrics.h>
#include <QtGui/qguiapplication.h>
#include <QtGui/qpainter.h>
#include <QtQuick/qquickwindow.h>

#include <algorithm>
#include <cmath>

namespace {

// The longest start of `word` that fits `width`, at least one character.
qsizetype fittingPrefix(const QFontMetricsF &fm, const QString &word, qreal width) {
    qsizetype n = 1;
    while (n < word.size() && fm.horizontalAdvance(word.left(n + 1)) <= width)
        ++n;
    return n;
}

QString withoutTrailingSpace(QString s) {
    while (!s.isEmpty() && s.back().isSpace())
        s.chop(1);
    return s;
}

void appendWrapped(QStringList *out, const QString &paragraph, const QFontMetricsF &fm, qreal width,
                   QQuickText::WrapMode wrap) {
    if (width < 0 || wrap == QQuickText::NoWrap || fm.horizontalAdvance(paragraph) <= width) {
        out->append(paragraph);
        return;
    }
    if (wrap == QQuickText::WrapAnywhere) {
        QString rest = paragraph;
        while (!rest.isEmpty()) {
            const qsizetype n = fittingPrefix(fm, rest, width);
            out->append(rest.left(n));
            rest = rest.mid(n);
        }
        return;
    }
    // Words, with the spaces that follow each.
    QStringList words;
    QString current;
    for (const QChar c : paragraph) {
        current.append(c);
        if (c.isSpace()) {
            words.append(current);
            current.clear();
        }
    }
    if (!current.isEmpty())
        words.append(current);
    QString line;
    for (const QString &word : std::as_const(words)) {
        const QString candidate = line + word;
        if (line.isEmpty() || fm.horizontalAdvance(candidate.trimmed()) <= width) {
            line = candidate;
        } else {
            out->append(withoutTrailingSpace(line));
            line = word;
        }
        // A word wider than the line breaks anywhere, unless it may only break between words.
        while (wrap == QQuickText::Wrap && fm.horizontalAdvance(line.trimmed()) > width && line.trimmed().size() > 1) {
            const qsizetype n = fittingPrefix(fm, line, width);
            out->append(line.left(n));
            line = line.mid(n);
        }
    }
    out->append(withoutTrailingSpace(line));
}

} // namespace

// QQuickText

QQuickText::QQuickText(QQuickItem *parent) : QQuickItem(parent) {
    setFlag(ItemHasContents);
    relayout();
}

QQuickText::~QQuickText() = default;

QStringList QQuickText::layoutLines(const QString &text, const QFont &font, qreal width, WrapMode wrap) {
    const QFontMetricsF fm(font);
    QStringList lines;
    QString plain = text;
    plain.replace(QChar(0x2028), u'\n');
    for (const QString &paragraph : plain.split(u'\n'))
        appendWrapped(&lines, paragraph, fm, width, wrap);
    return lines;
}

void QQuickText::relayout() {
    if (m_layingOut)
        return;
    m_layingOut = true;
    const qreal startWidth = width();
    const QFontMetricsF fm(m_font);
    const qreal hPad = leftPadding() + rightPadding();
    const qreal vPad = topPadding() + bottomPadding();
    // Wrapping and eliding need a width set on the item, not one that follows the text.
    const bool hasWidth = widthValid();
    const qreal available = hasWidth ? std::max(qreal(0), width() - hPad) : -1;
    QStringList lines = layoutLines(m_text, m_font, m_wrapMode == NoWrap ? -1 : available, m_wrapMode);
    bool truncatedNow = false;
    if (lines.size() > m_maximumLineCount) {
        lines = lines.mid(0, std::max(1, m_maximumLineCount));
        truncatedNow = true;
        if (m_elide == ElideRight)
            lines.last() += QStringLiteral("\u2026");
    }
    const qreal lineStep = fm.height() * m_lineHeight;
    if (m_elide != ElideNone && hasWidth) {
        const QFontMetrics fmi(m_font);
        for (QString &line : lines) {
            if (fm.horizontalAdvance(line) > available) {
                line = fmi.elidedText(line, static_cast<Qt::TextElideMode>(m_elide), static_cast<int>(available));
                truncatedNow = true;
            }
        }
        // Lines below the height of the item are dropped, the last one elided.
        if (heightValid() && m_wrapMode != NoWrap && lineStep > 0) {
            const auto fit = static_cast<qsizetype>(std::max(qreal(1), std::floor((height() - vPad) / lineStep)));
            if (lines.size() > fit) {
                lines = lines.mid(0, fit);
                lines.last() = fmi.elidedText(lines.last() + QStringLiteral(" \u2026"), Qt::ElideRight,
                                              static_cast<int>(available));
                truncatedNow = true;
            }
        }
    }
    qreal w = 0;
    for (const QString &line : std::as_const(lines))
        w = std::max(w, fm.horizontalAdvance(line));
    const QSizeF content(w, lines.isEmpty() ? 0 : fm.height() + lineStep * static_cast<qreal>(lines.size() - 1));
    const int oldCount = lineCount();
    m_lines = lines;
    if (oldCount != lineCount())
        emit lineCountChanged();
    if (truncatedNow != m_truncated) {
        m_truncated = truncatedNow;
        emit truncatedChanged();
    }
    if (!qFuzzyCompare(content.width(), m_contentSize.width())) {
        m_contentSize.setWidth(content.width());
        emit contentWidthChanged(content.width());
    }
    if (!qFuzzyCompare(content.height(), m_contentSize.height())) {
        m_contentSize.setHeight(content.height());
        emit contentHeightChanged(content.height());
    }
    // The natural width is that of the longest paragraph, unwrapped.
    qreal natural = 0;
    for (const QString &paragraph : QString(m_text).replace(QChar(0x2028), u'\n').split(u'\n'))
        natural = std::max(natural, fm.horizontalAdvance(paragraph));
    if (m_wrapMode == NoWrap || !hasWidth)
        natural = std::max(natural, content.width());
    setImplicitSize(std::ceil(natural + hPad), std::ceil(content.height() + vPad));
    m_layingOut = false;
    // A new implicit size can make the item's owner resize it at once, while this layout still ran and ignored the
    // change; the text is laid out again for the width it ends up with.
    if (widthValid() && !qFuzzyCompare(width(), startWidth) && m_relayouts < 2) {
        ++m_relayouts;
        relayout();
        --m_relayouts;
        return;
    }
    update();
}

void QQuickText::setText(const QString &text) {
    if (text == m_text)
        return;
    m_text = text;
    relayout();
    emit textChanged(text);
}

void QQuickText::setFont(const QFont &font) {
    if (font == m_font)
        return;
    m_font = font;
    relayout();
    emit fontChanged(font);
}

void QQuickText::setColor(const QColor &color) {
    if (color == m_color)
        return;
    m_color = color;
    update();
    emit colorChanged();
}

void QQuickText::setStyleColor(const QColor &color) {
    if (color == m_styleColor)
        return;
    m_styleColor = color;
    update();
    emit styleColorChanged();
}

void QQuickText::setStyle(TextStyle style) {
    if (style == m_style)
        return;
    m_style = style;
    update();
    emit styleChanged(style);
}

void QQuickText::setHAlign(HAlignment align) {
    if (align == m_hAlign)
        return;
    m_hAlign = align;
    update();
    emit horizontalAlignmentChanged(align);
}

void QQuickText::setVAlign(VAlignment align) {
    if (align == m_vAlign)
        return;
    m_vAlign = align;
    update();
    emit verticalAlignmentChanged(align);
}

void QQuickText::setWrapMode(WrapMode mode) {
    if (mode == m_wrapMode)
        return;
    m_wrapMode = mode;
    relayout();
    emit wrapModeChanged();
}

void QQuickText::setElideMode(TextElideMode mode) {
    if (mode == m_elide)
        return;
    m_elide = mode;
    relayout();
    emit elideModeChanged(mode);
}

void QQuickText::setTextFormat(TextFormat format) {
    if (format == m_format)
        return;
    m_format = format;
    emit textFormatChanged(format);
}

void QQuickText::setMaximumLineCount(int lines) {
    if (lines == m_maximumLineCount)
        return;
    m_maximumLineCount = lines;
    relayout();
    emit maximumLineCountChanged();
}

void QQuickText::setLineHeight(qreal lineHeight) {
    if (qFuzzyCompare(lineHeight, m_lineHeight))
        return;
    m_lineHeight = lineHeight;
    relayout();
    emit lineHeightChanged(lineHeight);
}

void QQuickText::setPadding(qreal padding) {
    if (qFuzzyCompare(padding, m_padding))
        return;
    m_padding = padding;
    relayout();
    emit paddingChanged();
}

void QQuickText::setOnePadding(int side, qreal padding) {
    const auto i = static_cast<size_t>(side);
    if (qFuzzyCompare(padding, m_paddings[i]))
        return;
    m_paddings[i] = padding;
    relayout();
    switch (side) {
    case 0:
        emit leftPaddingChanged();
        break;
    case 1:
        emit rightPaddingChanged();
        break;
    case 2:
        emit topPaddingChanged();
        break;
    default:
        emit bottomPaddingChanged();
        break;
    }
}

void QQuickText::geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) {
    QQuickItem::geometryChange(newGeometry, oldGeometry);
    const bool widthChanged = !qFuzzyCompare(newGeometry.width(), oldGeometry.width());
    const bool heightChanged = !qFuzzyCompare(newGeometry.height(), oldGeometry.height());
    if (widthChanged || (heightChanged && m_elide != ElideNone))
        relayout();
    else if (heightChanged)
        update(); // the lines keep their place in the item when it only moves, so its picture stays as it is
}

void QQuickText::componentComplete() {
    QQuickItem::componentComplete();
    relayout();
}

QSGNode *QQuickText::updatePaintNode(QSGNode *oldNode, UpdatePaintNodeData *) {
    auto *node = static_cast<QtQuickPrivate::FunctionNode *>(oldNode);
    if (!node)
        node = new QtQuickPrivate::FunctionNode(nullptr);
    const QFontMetricsF fm(m_font);
    const QRectF box(leftPadding(), topPadding(), width() - leftPadding() - rightPadding(),
                     height() - topPadding() - bottomPadding());
    qreal y = box.top();
    if (m_vAlign == AlignBottom)
        y = box.bottom() - m_contentSize.height();
    else if (m_vAlign == AlignVCenter)
        y = box.top() + (box.height() - m_contentSize.height()) / 2;
    struct Run {
        QPointF pos;
        QString text;
    };
    std::vector<Run> runs;
    const qreal lineStep = fm.height() * m_lineHeight;
    for (const QString &line : std::as_const(m_lines)) {
        const qreal w = fm.horizontalAdvance(line);
        qreal x = box.left();
        if (m_hAlign == AlignRight)
            x = box.right() - w;
        else if (m_hAlign == AlignHCenter)
            x = box.left() + (box.width() - w) / 2;
        runs.push_back(Run{QPointF(x, y + fm.ascent()), line});
        y += lineStep;
    }
    const QFont font = m_font;
    const QColor color = m_color;
    const QColor styleColor = m_styleColor;
    const TextStyle style = m_style;
    const bool smoothText = antialiasing() || smooth();
    // Where the glyphs can be: the advance and height of each line, with room for overhangs and the style's offset.
    QRectF bounds;
    const qreal padX = fm.height() / 2 + 1;
    const qreal padY = fm.height() / 4 + 2;
    for (const Run &r : runs) {
        const QRectF line(r.pos.x(), r.pos.y() - fm.ascent(), fm.horizontalAdvance(r.text), fm.height());
        bounds |= line.adjusted(-padX, -padY, padX, padY);
    }
    node->setFunction([runs, font, color, styleColor, style, smoothText](QPainter *p) {
        p->setFont(font);
        p->setRenderHint(QPainter::TextAntialiasing, smoothText);
        for (const Run &r : runs) {
            if (style != Normal) {
                p->setPen(styleColor);
                if (style == Outline) {
                    for (const QPointF offset : {QPointF(-1, 0), QPointF(1, 0), QPointF(0, -1), QPointF(0, 1)})
                        p->drawText(r.pos + offset, r.text);
                } else {
                    p->drawText(r.pos + QPointF(0, style == Raised ? 1 : -1), r.text);
                }
            }
            p->setPen(color);
            p->drawText(r.pos, r.text);
        }
    });
    node->setPaintBounds(bounds);
    return node;
}

// QQuickTextInput

QQuickTextInput::QQuickTextInput(QQuickItem *parent) : QQuickItem(parent) {
    setFlag(ItemHasContents);
    setFlag(ItemAcceptsInputMethod);
    setAcceptedMouseButtons(Qt::LeftButton);
    setActiveFocusOnTab(true);
    updateImplicitSize();
}

QQuickTextInput::~QQuickTextInput() = default;

QString QQuickTextInput::displayText() const {
    switch (m_echoMode) {
    case NoEcho:
        return QString();
    case Password:
        return m_passwordCharacter.left(1).repeated(m_text.size());
    case PasswordEchoOnEdit:
        return hasActiveFocus() ? m_text : m_passwordCharacter.left(1).repeated(m_text.size());
    case Normal:
        break;
    }
    return m_text;
}

void QQuickTextInput::setTextInternal(const QString &text, bool edited) {
    QString t = text.left(m_maxLength);
    if (t == m_text)
        return;
    m_text = t;
    m_cursor = std::min(m_cursor, static_cast<int>(m_text.size()));
    m_anchor = std::min(m_anchor, static_cast<int>(m_text.size()));
    const bool acceptable = hasAcceptableInput();
    updateImplicitSize();
    updateScroll();
    update();
    emit textChanged();
    emit displayTextChanged();
    if (edited)
        emit textEdited();
    if (acceptable != m_acceptable) {
        m_acceptable = acceptable;
        emit acceptableInputChanged();
    }
}

void QQuickTextInput::setText(const QString &text) {
    setTextInternal(text, false);
    moveCursor(static_cast<int>(m_text.size()), false);
}

void QQuickTextInput::setFont(const QFont &font) {
    if (font == m_font)
        return;
    m_font = font;
    updateImplicitSize();
    update();
    emit fontChanged(font);
    emit cursorRectangleChanged();
}

void QQuickTextInput::setColor(const QColor &color) {
    if (color == m_color)
        return;
    m_color = color;
    update();
    emit colorChanged();
}

void QQuickTextInput::setSelectionColor(const QColor &color) {
    if (color == m_selectionColor)
        return;
    m_selectionColor = color;
    update();
    emit selectionColorChanged();
}

void QQuickTextInput::setSelectedTextColor(const QColor &color) {
    if (color == m_selectedTextColor)
        return;
    m_selectedTextColor = color;
    update();
    emit selectedTextColorChanged();
}

void QQuickTextInput::setHAlign(QQuickText::HAlignment align) {
    if (align == m_hAlign)
        return;
    m_hAlign = align;
    update();
    emit horizontalAlignmentChanged(align);
}

void QQuickTextInput::setVAlign(QQuickText::VAlignment align) {
    if (align == m_vAlign)
        return;
    m_vAlign = align;
    update();
    emit verticalAlignmentChanged(align);
}

void QQuickTextInput::setReadOnly(bool readOnly) {
    if (readOnly == m_readOnly)
        return;
    m_readOnly = readOnly;
    setFlag(ItemAcceptsInputMethod, !readOnly);
    emit readOnlyChanged(readOnly);
}

void QQuickTextInput::setMaxLength(int length) {
    if (length == m_maxLength)
        return;
    m_maxLength = std::max(0, length);
    setTextInternal(m_text, false);
    emit maximumLengthChanged(m_maxLength);
}

void QQuickTextInput::setEchoMode(EchoMode mode) {
    if (mode == m_echoMode)
        return;
    m_echoMode = mode;
    updateImplicitSize();
    update();
    emit echoModeChanged(mode);
    emit displayTextChanged();
}

void QQuickTextInput::setPasswordCharacter(const QString &character) {
    if (character == m_passwordCharacter)
        return;
    m_passwordCharacter = character;
    update();
    emit passwordCharacterChanged();
    emit displayTextChanged();
}

void QQuickTextInput::setCursorPosition(int position) { moveCursor(position, false); }

void QQuickTextInput::setCursorVisible(bool visible) {
    if (visible == m_cursorVisible)
        return;
    m_cursorVisible = visible;
    update();
    emit cursorVisibleChanged(visible);
}

void QQuickTextInput::setValidator(QValidator *validator) {
    if (validator == m_validator)
        return;
    m_validator = validator;
    emit validatorChanged();
    const bool acceptable = hasAcceptableInput();
    if (acceptable != m_acceptable) {
        m_acceptable = acceptable;
        emit acceptableInputChanged();
    }
}

bool QQuickTextInput::hasAcceptableInput() const {
    if (!m_validator)
        return true;
    QString t = m_text;
    int pos = m_cursor;
    return m_validator->validate(t, pos) == QValidator::Acceptable;
}

void QQuickTextInput::setFocusOnPress(bool focusOnPress) {
    if (focusOnPress == m_focusOnPress)
        return;
    m_focusOnPress = focusOnPress;
    emit activeFocusOnPressChanged(focusOnPress);
}

void QQuickTextInput::setAutoScroll(bool autoScroll) {
    if (autoScroll == m_autoScroll)
        return;
    m_autoScroll = autoScroll;
    updateScroll();
    emit autoScrollChanged(autoScroll);
}

void QQuickTextInput::setSelectByMouse(bool select) {
    if (select == m_selectByMouse)
        return;
    m_selectByMouse = select;
    emit selectByMouseChanged(select);
}

void QQuickTextInput::setPadding(qreal padding) {
    if (qFuzzyCompare(padding, m_padding))
        return;
    m_padding = padding;
    updateImplicitSize();
    update();
    emit paddingChanged();
}

qreal QQuickTextInput::contentWidth() const {
    return QFontMetricsF(m_font).horizontalAdvance(displayText() + m_preedit);
}

qreal QQuickTextInput::contentHeight() const { return QFontMetricsF(m_font).height(); }

void QQuickTextInput::updateImplicitSize() {
    setImplicitSize(std::ceil(contentWidth() + 2 * m_padding + 1), std::ceil(contentHeight() + 2 * m_padding));
    emit contentSizeChanged();
}

qreal QQuickTextInput::textX() const {
    const qreal avail = width() - 2 * m_padding;
    const qreal w = contentWidth();
    if (w > avail && m_autoScroll)
        return m_padding - m_scroll;
    if (m_hAlign == QQuickText::AlignRight)
        return m_padding + avail - w;
    if (m_hAlign == QQuickText::AlignHCenter)
        return m_padding + (avail - w) / 2;
    return m_padding;
}

qreal QQuickTextInput::textY() const {
    const qreal h = contentHeight();
    if (m_vAlign == QQuickText::AlignBottom)
        return height() - m_padding - h;
    if (m_vAlign == QQuickText::AlignVCenter)
        return (height() - h) / 2;
    return m_padding;
}

qreal QQuickTextInput::xOf(int position) const {
    const QString shown = displayText();
    return QFontMetricsF(m_font).horizontalAdvance(shown.left(std::clamp(position, 0, static_cast<int>(shown.size()))));
}

void QQuickTextInput::updateScroll() {
    const qreal avail = width() - 2 * m_padding;
    const qreal w = contentWidth();
    if (!m_autoScroll || w <= avail) {
        m_scroll = 0;
        return;
    }
    const qreal cx = xOf(m_cursor);
    if (cx - m_scroll > avail)
        m_scroll = cx - avail;
    if (cx - m_scroll < 0)
        m_scroll = cx;
    m_scroll = std::clamp(m_scroll, qreal(0), std::max(qreal(0), w - avail + 1));
}

QRectF QQuickTextInput::positionToRectangle(int position) const {
    return QRectF(textX() + xOf(position), textY(), 1, contentHeight());
}

QRectF QQuickTextInput::cursorRectangle() const { return positionToRectangle(m_cursor); }

int QQuickTextInput::positionAt(qreal x, qreal) const {
    const QString shown = displayText();
    const qreal local = x - textX();
    int best = 0;
    qreal bestDistance = std::abs(local);
    for (int i = 1; i <= shown.size(); ++i) {
        const qreal distance = std::abs(local - xOf(i));
        if (distance < bestDistance) {
            bestDistance = distance;
            best = i;
        }
    }
    return best;
}

QString QQuickTextInput::selectedText() const {
    return m_text.mid(selectionStart(), selectionEnd() - selectionStart());
}

void QQuickTextInput::moveCursor(int position, bool select) {
    position = std::clamp(position, 0, static_cast<int>(m_text.size()));
    const int oldStart = selectionStart();
    const int oldEnd = selectionEnd();
    const int oldCursor = m_cursor;
    m_cursor = position;
    if (!select)
        m_anchor = position;
    updateScroll();
    update();
    if (oldCursor != m_cursor) {
        emit cursorPositionChanged();
        emit cursorRectangleChanged();
    }
    if (oldStart != selectionStart())
        emit selectionStartChanged();
    if (oldEnd != selectionEnd())
        emit selectionEndChanged();
    if (oldStart != selectionStart() || oldEnd != selectionEnd())
        emit selectedTextChanged();
}

void QQuickTextInput::replaceSelection(const QString &text, bool edited) {
    const int start = selectionStart();
    QString t = m_text;
    t.replace(start, selectionEnd() - start, text);
    if (t.size() > m_maxLength)
        return;
    if (m_validator && edited) {
        int pos = start + static_cast<int>(text.size());
        QString check = t;
        if (m_validator->validate(check, pos) == QValidator::Invalid)
            return;
    }
    m_anchor = m_cursor = start;
    setTextInternal(t, edited);
    moveCursor(start + static_cast<int>(text.size()), false);
}

void QQuickTextInput::selectAll() {
    m_anchor = 0;
    moveCursor(static_cast<int>(m_text.size()), true);
}

void QQuickTextInput::select(int start, int end) {
    m_anchor = std::clamp(start, 0, static_cast<int>(m_text.size()));
    moveCursor(end, true);
}

void QQuickTextInput::deselect() { moveCursor(m_cursor, false); }

void QQuickTextInput::insert(int position, const QString &text) {
    if (m_readOnly)
        return;
    m_anchor = m_cursor = std::clamp(position, 0, static_cast<int>(m_text.size()));
    replaceSelection(text, false);
}

void QQuickTextInput::remove(int start, int end) {
    if (start > end)
        std::swap(start, end);
    m_anchor = std::clamp(start, 0, static_cast<int>(m_text.size()));
    m_cursor = std::clamp(end, 0, static_cast<int>(m_text.size()));
    replaceSelection(QString(), false);
}

void QQuickTextInput::clear() {
    m_anchor = m_cursor = 0;
    setTextInternal(QString(), false);
    moveCursor(0, false);
}

void QQuickTextInput::copy() {
    if (m_echoMode != Normal || selectionStart() == selectionEnd())
        return;
    if (QClipboard *cb = QGuiApplication::clipboard())
        cb->setText(selectedText());
}

void QQuickTextInput::cut() {
    if (m_readOnly || m_echoMode != Normal)
        return;
    copy();
    replaceSelection(QString(), true);
}

void QQuickTextInput::paste() {
    if (m_readOnly)
        return;
    if (QClipboard *cb = QGuiApplication::clipboard())
        replaceSelection(cb->text().remove(u'\n').remove(u'\r'), true);
}

QVariant QQuickTextInput::inputMethodQuery(Qt::InputMethodQuery query) const {
    switch (query) {
    case Qt::ImEnabled:
        return !m_readOnly && isEnabled();
    case Qt::ImCursorPosition:
        return m_cursor;
    case Qt::ImSurroundingText:
        return m_echoMode == Normal ? m_text : QString();
    case Qt::ImCurrentSelection:
        return m_echoMode == Normal ? selectedText() : QString();
    case Qt::ImAnchorPosition:
        return m_anchor;
    case Qt::ImCursorRectangle:
        return cursorRectangle();
    case Qt::ImMaximumTextLength:
        return m_maxLength;
    case Qt::ImHints: {
        int hints = 0;
        if (m_echoMode != Normal)
            hints |= Qt::ImhHiddenText | Qt::ImhSensitiveData | Qt::ImhNoPredictiveText;
        return hints;
    }
    default:
        return QQuickItem::inputMethodQuery(query);
    }
}

void QQuickTextInput::inputMethodEvent(QInputMethodEvent *event) {
    if (m_readOnly) {
        event->ignore();
        return;
    }
    if (event->replacementLength() > 0) {
        m_anchor = std::clamp(m_cursor + event->replacementStart(), 0, static_cast<int>(m_text.size()));
        m_cursor = std::clamp(m_anchor + event->replacementLength(), 0, static_cast<int>(m_text.size()));
    }
    if (!event->commitString().isEmpty() || event->replacementLength() > 0)
        replaceSelection(event->commitString(), true);
    if (event->preeditString() != m_preedit) {
        m_preedit = event->preeditString();
        updateImplicitSize();
        update();
        emit preeditTextChanged();
    }
    event->accept();
}

void QQuickTextInput::keyPressEvent(QKeyEvent *event) {
    const bool shift = event->modifiers() & Qt::ShiftModifier;
    const bool control = event->modifiers() & (Qt::ControlModifier | Qt::MetaModifier);
    switch (event->key()) {
    case Qt::Key_Left:
        moveCursor(!shift && selectionStart() != selectionEnd() ? selectionStart() : m_cursor - 1, shift);
        break;
    case Qt::Key_Right:
        moveCursor(!shift && selectionStart() != selectionEnd() ? selectionEnd() : m_cursor + 1, shift);
        break;
    case Qt::Key_Home:
        moveCursor(0, shift);
        break;
    case Qt::Key_End:
        moveCursor(static_cast<int>(m_text.size()), shift);
        break;
    case Qt::Key_Backspace:
        if (m_readOnly)
            break;
        if (selectionStart() == selectionEnd())
            m_anchor = std::max(0, m_cursor - 1);
        replaceSelection(QString(), true);
        break;
    case Qt::Key_Delete:
        if (m_readOnly)
            break;
        if (selectionStart() == selectionEnd())
            m_anchor = std::min(static_cast<int>(m_text.size()), m_cursor + 1);
        replaceSelection(QString(), true);
        break;
    case Qt::Key_Return:
    case Qt::Key_Enter:
        if (hasAcceptableInput()) {
            emit accepted();
            emit editingFinished();
        }
        // Keys.onReturnPressed and the items around still see it, as with Qt Quick.
        event->ignore();
        return;
    default:
        if (control && event->key() == Qt::Key_A) {
            selectAll();
        } else if (control && event->key() == Qt::Key_C) {
            copy();
        } else if (control && event->key() == Qt::Key_X) {
            cut();
        } else if (control && event->key() == Qt::Key_V) {
            paste();
        } else if (!m_readOnly && !control && !event->text().isEmpty() && event->text().at(0).isPrint()) {
            replaceSelection(event->text(), true);
        } else {
            event->ignore();
            return;
        }
        break;
    }
    event->accept();
}

void QQuickTextInput::mousePressEvent(QMouseEvent *event) {
    const bool hadFocus = hasActiveFocus();
    if (m_focusOnPress)
        forceActiveFocus(Qt::MouseFocusReason);
    // Pressed again while it has the focus: the keyboard comes back, if the user put it away.
    if (hadFocus && m_focusOnPress && window())
        QQuickWindowPrivate::get(window())->updateInputPanel();
    moveCursor(positionAt(event->position().x()), (event->modifiers() & Qt::ShiftModifier) && m_selectByMouse);
    event->accept();
}

void QQuickTextInput::mouseMoveEvent(QMouseEvent *event) {
    if (m_selectByMouse)
        moveCursor(positionAt(event->position().x()), true);
    event->accept();
}

void QQuickTextInput::mouseReleaseEvent(QMouseEvent *event) { event->accept(); }

void QQuickTextInput::mouseDoubleClickEvent(QMouseEvent *event) {
    if (m_selectByMouse)
        selectAll();
    event->accept();
}

void QQuickTextInput::focusInEvent(QFocusEvent *event) {
    setCursorVisible(true);
    if (m_echoMode == PasswordEchoOnEdit) {
        updateImplicitSize();
        emit displayTextChanged();
    }
    QQuickItem::focusInEvent(event);
}

void QQuickTextInput::focusOutEvent(QFocusEvent *event) {
    setCursorVisible(false);
    if (m_echoMode == PasswordEchoOnEdit) {
        updateImplicitSize();
        emit displayTextChanged();
    }
    if (hasAcceptableInput())
        emit editingFinished();
    QQuickItem::focusOutEvent(event);
}

void QQuickTextInput::geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) {
    QQuickItem::geometryChange(newGeometry, oldGeometry);
    updateScroll();
    update();
}

QSGNode *QQuickTextInput::updatePaintNode(QSGNode *oldNode, UpdatePaintNodeData *) {
    auto *node = static_cast<QtQuickPrivate::FunctionNode *>(oldNode);
    if (!node)
        node = new QtQuickPrivate::FunctionNode(nullptr);
    const QFontMetricsF fm(m_font);
    const QString shown = displayText();
    const qreal x = textX();
    const qreal y = textY();
    const qreal baseline = y + fm.ascent();
    const QRectF clip(0, 0, width(), height());
    const int s = selectionStart();
    const int e = selectionEnd();
    const QRectF selection(x + xOf(s), y, xOf(e) - xOf(s), fm.height());
    const QString before = shown.left(s);
    const QString selected = shown.mid(s, e - s);
    const QString after = shown.mid(e);
    const QString preedit = m_preedit;
    const qreal cursorX = x + xOf(m_cursor);
    const QFont font = m_font;
    const QColor color = m_color;
    const QColor selColor = m_selectionColor;
    const QColor selTextColor = m_selectedTextColor;
    const bool cursor = m_cursorVisible && hasActiveFocus() && !m_readOnly;
    node->setFunction([=](QPainter *p) {
        p->save();
        p->setClipRect(clip, Qt::IntersectClip);
        p->setFont(font);
        p->setPen(color);
        p->drawText(QPointF(x, baseline), before);
        if (!selected.isEmpty()) {
            p->fillRect(selection, selColor);
            p->setPen(selTextColor);
            p->drawText(QPointF(selection.left(), baseline), selected);
            p->setPen(color);
        }
        const qreal afterX = selection.right();
        if (!preedit.isEmpty()) {
            // The text being composed, underlined, at the cursor.
            const qreal pw = QFontMetricsF(font).horizontalAdvance(preedit);
            p->drawText(QPointF(cursorX, baseline), preedit);
            p->drawLine(QPointF(cursorX, baseline + 2), QPointF(cursorX + pw, baseline + 2));
            p->drawText(QPointF(afterX + pw, baseline), after);
        } else {
            p->drawText(QPointF(afterX, baseline), after);
        }
        if (cursor)
            p->fillRect(QRectF(cursorX, selection.top(), 1, selection.height()), color);
        p->restore();
    });
    return node;
}

#include "moc_qquicktext_p.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
