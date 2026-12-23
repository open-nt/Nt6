// MIT License - see LICENSE
// TextArea of QtQuick.Controls: plain text in several lines, with its own lines and editing. It is not a TextEdit
// and has no rich text: the layout and editing below are its own.
#include "qquicktextarea_p.h"

#include "qquickcontrol_p.h"
#include "qquickflickable_p.h"
#include "qsgpainternode_p.h"

#include <QtGui/qclipboard.h>
#include <QtGui/qevent.h>
#include <QtGui/qfontmetrics.h>
#include <QtGui/qguiapplication.h>
#include <QtGui/qpainter.h>
#include <QtGui/qstylehints.h>
#include <QtQml/qqml.h>

#include <algorithm>
#include <cmath>

namespace {

constexpr int holdDelay = 800;
// Undo keeps this many steps.
constexpr qsizetype undoLimit = 1000;

bool isWordChar(QChar c) { return c.isLetterOrNumber() || c == u'_'; }

// The number of characters from `start` that fit `width`, at least one.
qsizetype fittingLength(const QFontMetricsF &fm, const QString &text, qsizetype start, qsizetype end, qreal width) {
    qsizetype lo = 1;
    qsizetype hi = end - start;
    // The widest prefix that fits, by bisection: advances grow with length.
    while (lo < hi) {
        const qsizetype mid = (lo + hi + 1) / 2;
        if (fm.horizontalAdvance(text.mid(start, mid)) <= width)
            lo = mid;
        else
            hi = mid - 1;
    }
    return lo;
}

QString withoutTrailingSpace(QString s) {
    while (!s.isEmpty() && s.back().isSpace())
        s.chop(1);
    return s;
}

} // namespace

// QQuickTextAreaAttached

QQuickTextAreaAttached::QQuickTextAreaAttached(QObject *parent) : QObject(parent) {}

QQuickTextAreaAttached::~QQuickTextAreaAttached() = default;

void QQuickTextAreaAttached::setFlickable(QQuickTextArea *textArea) {
    if (m_textArea == textArea)
        return;
    auto *flickable = qobject_cast<QQuickFlickable *>(parent());
    if (!flickable) {
        qWarning("TextArea.flickable must be attached to a Flickable");
        return;
    }
    if (m_textArea)
        m_textArea->setFlickable(nullptr);
    m_textArea = textArea;
    if (textArea)
        textArea->setFlickable(flickable);
    emit flickableChanged();
}

// QQuickTextArea

QQuickTextArea::QQuickTextArea(QQuickItem *parent) : QQuickItem(parent) {
    setFlag(ItemHasContents);
    setFlag(ItemAcceptsInputMethod);
    setAcceptedMouseButtons(Qt::LeftButton);
    setAcceptHoverEvents(true);
    setActiveFocusOnTab(true);
    m_color = QQuickControlColors::windowText();
    m_selectionColor = QQuickControlColors::accent();
    m_selectedTextColor = QQuickControlColors::accentText();
    m_placeholderColor = QQuickControlColors::placeholderText();
    // The look of TextField: a frame in the base colour, drawn in the accent colour while the area has focus.
    auto *visual = new QQuickControlVisual(
        this,
        [this](QPainter *painter, const QSizeF &size) {
            painter->setRenderHint(QPainter::Antialiasing);
            const bool focused = hasActiveFocus();
            painter->setPen(QPen(focused ? QQuickControlColors::accent()
                                         : QQuickControlPaint::dimmed(QQuickControlColors::border(), isEnabled()),
                                 focused ? 2 : 1));
            painter->setBrush(isEnabled() ? QQuickControlColors::base() : QQuickControlColors::window());
            painter->drawRect(QRectF(QPointF(), size).adjusted(1, 1, -1, -1));
        },
        200, 40);
    setBackground(visual);
    m_ownBackground = true;
    auto *placeholder = new QQuickText(this);
    placeholder->setColor(m_placeholderColor);
    placeholder->setFont(m_font);
    placeholder->setWrapMode(QQuickText::Wrap);
    placeholder->setElideMode(QQuickText::ElideRight);
    m_placeholderItem = placeholder;
    m_holdTimer.setSingleShot(true);
    m_holdTimer.setInterval(holdDelay);
    connect(&m_holdTimer, &QTimer::timeout, this, [this] {
        if (!m_mousePressed)
            return;
        m_held = true;
        m_mouseEvent.reset(m_pressPos.x(), m_pressPos.y(), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier, false, true);
        emit pressAndHold(&m_mouseEvent);
    });
    connect(this, &QQuickItem::activeFocusChanged, this, [this] {
        if (m_background)
            m_background->update();
        update();
    });
    connect(this, &QQuickItem::enabledChanged, this, [this] {
        if (m_background)
            m_background->update();
    });
    if (QClipboard *cb = QGuiApplication::clipboard())
        connect(cb, &QClipboard::dataChanged, this, [this] { emit canPasteChanged(); });
    relayout();
    updatePlaceholder();
}

QQuickTextArea::~QQuickTextArea() {
    if (m_background)
        QQuickItemPrivate::get(m_background)->removeChangeListener(this, -1);
    if (m_flickable)
        QQuickItemPrivate::get(m_flickable)->removeChangeListener(this, -1);
}

QQuickTextAreaAttached *QQuickTextArea::qmlAttachedProperties(QObject *object) {
    return new QQuickTextAreaAttached(object);
}

// Properties

void QQuickTextArea::setText(const QString &text) {
    if (m_text == text)
        return;
    // Setting the text starts a new history, as in Qt.
    const bool couldUndo = canUndo();
    const bool couldRedo = canRedo();
    m_undo.clear();
    m_redo.clear();
    m_lastEdit = EditKind::Other;
    const int oldStart = selectionStart();
    const int oldEnd = selectionEnd();
    const int oldCursor = m_cursor;
    applyText(text);
    m_cursor = std::min(m_cursor, length());
    m_anchor = m_cursor;
    emitSelectionChanges(oldStart, oldEnd, oldCursor);
    if (couldUndo)
        emit canUndoChanged();
    if (couldRedo)
        emit canRedoChanged();
}

void QQuickTextArea::setFont(const QFont &font) {
    if (m_font == font)
        return;
    m_font = font;
    if (m_placeholderItem)
        m_placeholderItem->setFont(font);
    relayout();
    emit fontChanged(font);
    emit cursorRectangleChanged();
}

void QQuickTextArea::setColor(const QColor &color) {
    if (m_color == color)
        return;
    m_color = color;
    update();
    emit colorChanged();
}

void QQuickTextArea::setSelectionColor(const QColor &color) {
    if (m_selectionColor == color)
        return;
    m_selectionColor = color;
    update();
    emit selectionColorChanged();
}

void QQuickTextArea::setSelectedTextColor(const QColor &color) {
    if (m_selectedTextColor == color)
        return;
    m_selectedTextColor = color;
    update();
    emit selectedTextColorChanged();
}

void QQuickTextArea::setHAlign(QQuickText::HAlignment align) {
    if (m_hAlign == align)
        return;
    m_hAlign = align;
    if (m_placeholderItem)
        m_placeholderItem->setHAlign(align);
    update();
    emit horizontalAlignmentChanged(align);
    emit cursorRectangleChanged();
}

void QQuickTextArea::setVAlign(QQuickText::VAlignment align) {
    if (m_vAlign == align)
        return;
    m_vAlign = align;
    if (m_placeholderItem)
        m_placeholderItem->setVAlign(align);
    update();
    emit verticalAlignmentChanged(align);
    emit cursorRectangleChanged();
}

void QQuickTextArea::setWrapMode(WrapMode mode) {
    if (m_wrapMode == mode)
        return;
    m_wrapMode = mode;
    relayout();
    emit wrapModeChanged();
}

void QQuickTextArea::setTextFormat(TextFormat format) {
    if (m_textFormat == format)
        return;
    m_textFormat = format;
    emit textFormatChanged(format);
}

void QQuickTextArea::setReadOnly(bool readOnly) {
    if (m_readOnly == readOnly)
        return;
    m_readOnly = readOnly;
    setFlag(ItemAcceptsInputMethod, !readOnly);
    update();
    emit readOnlyChanged(readOnly);
}

void QQuickTextArea::setSelectByMouse(bool select) {
    if (m_selectByMouse == select)
        return;
    m_selectByMouse = select;
    emit selectByMouseChanged(select);
}

void QQuickTextArea::setSelectByKeyboard(bool select) {
    if (m_selectByKeyboard == select)
        return;
    m_selectByKeyboard = select;
    emit selectByKeyboardChanged(select);
}

void QQuickTextArea::setPersistentSelection(bool persistent) {
    if (m_persistentSelection == persistent)
        return;
    m_persistentSelection = persistent;
    emit persistentSelectionChanged();
}

void QQuickTextArea::setFocusOnPress(bool focusOnPress) {
    if (m_focusOnPress == focusOnPress)
        return;
    m_focusOnPress = focusOnPress;
    emit activeFocusOnPressChanged(focusOnPress);
}

void QQuickTextArea::setCursorPosition(int position) { moveCursor(position, false); }

void QQuickTextArea::setCursorVisible(bool visible) {
    if (m_cursorVisible == visible)
        return;
    m_cursorVisible = visible;
    update();
    emit cursorVisibleChanged(visible);
}

bool QQuickTextArea::canPaste() const {
    const QClipboard *cb = QGuiApplication::clipboard();
    return !m_readOnly && cb && !cb->text().isEmpty();
}

qreal QQuickTextArea::contentHeight() const { return lineHeight() * static_cast<qreal>(m_lines.size()); }

void QQuickTextArea::setPadding(qreal padding) {
    if (qFuzzyCompare(1 + m_padding, 1 + padding))
        return;
    m_padding = padding;
    relayout();
    emit paddingChanged();
    if (m_topPadding < 0)
        emit topPaddingChanged();
    if (m_leftPadding < 0)
        emit leftPaddingChanged();
    if (m_rightPadding < 0)
        emit rightPaddingChanged();
    if (m_bottomPadding < 0)
        emit bottomPaddingChanged();
}

void QQuickTextArea::resetPadding() { setPadding(8); }

void QQuickTextArea::setSidePadding(qreal *member, qreal padding, void (QQuickTextArea::*changed)()) {
    if (*member >= 0 && qFuzzyCompare(1 + *member, 1 + padding))
        return;
    *member = padding;
    relayout();
    (this->*changed)();
}

void QQuickTextArea::resetSidePadding(qreal *member, void (QQuickTextArea::*changed)()) {
    if (*member < 0)
        return;
    *member = -1;
    relayout();
    (this->*changed)();
}

void QQuickTextArea::setTopPadding(qreal padding) {
    setSidePadding(&m_topPadding, padding, &QQuickTextArea::topPaddingChanged);
}
void QQuickTextArea::resetTopPadding() { resetSidePadding(&m_topPadding, &QQuickTextArea::topPaddingChanged); }
void QQuickTextArea::setLeftPadding(qreal padding) {
    setSidePadding(&m_leftPadding, padding, &QQuickTextArea::leftPaddingChanged);
}
void QQuickTextArea::resetLeftPadding() { resetSidePadding(&m_leftPadding, &QQuickTextArea::leftPaddingChanged); }
void QQuickTextArea::setRightPadding(qreal padding) {
    setSidePadding(&m_rightPadding, padding, &QQuickTextArea::rightPaddingChanged);
}
void QQuickTextArea::resetRightPadding() { resetSidePadding(&m_rightPadding, &QQuickTextArea::rightPaddingChanged); }
void QQuickTextArea::setBottomPadding(qreal padding) {
    setSidePadding(&m_bottomPadding, padding, &QQuickTextArea::bottomPaddingChanged);
}
void QQuickTextArea::resetBottomPadding() { resetSidePadding(&m_bottomPadding, &QQuickTextArea::bottomPaddingChanged); }

void QQuickTextArea::setPlaceholderText(const QString &text) {
    if (m_placeholder == text)
        return;
    m_placeholder = text;
    updatePlaceholder();
    updateImplicitSize();
    emit placeholderTextChanged();
}

void QQuickTextArea::setPlaceholderTextColor(const QColor &color) {
    if (m_placeholderColor == color)
        return;
    m_placeholderColor = color;
    if (m_placeholderItem)
        m_placeholderItem->setColor(color);
    emit placeholderTextColorChanged();
}

void QQuickTextArea::setBackground(QQuickItem *background) {
    if (m_background == background)
        return;
    constexpr int types = QQuickItemChangeListener::ImplicitWidth | QQuickItemChangeListener::ImplicitHeight |
                          QQuickItemChangeListener::Destroyed;
    if (m_background) {
        QQuickItemPrivate::get(m_background)->removeChangeListener(this, types);
        if (m_ownBackground)
            delete m_background.data();
    }
    m_background = background;
    m_ownBackground = false;
    if (background) {
        background->setParentItem(m_flickable ? static_cast<QQuickItem *>(m_flickable) : this);
        if (qFuzzyIsNull(background->z()))
            background->setZ(-1);
        QQuickItemPrivate::get(background)->addChangeListener(this, types);
    }
    layoutParts();
    updateImplicitSize();
    emit backgroundChanged();
    emit implicitBackgroundWidthChanged();
    emit implicitBackgroundHeightChanged();
}

void QQuickTextArea::setHoverEnabled(bool enabled) {
    if (acceptHoverEvents() == enabled)
        return;
    setAcceptHoverEvents(enabled);
    if (!enabled && m_hovered) {
        m_hovered = false;
        emit hoveredChanged();
    }
    emit hoverEnabledChanged();
}

void QQuickTextArea::setFocusReason(Qt::FocusReason reason) {
    if (m_focusReason == reason)
        return;
    m_focusReason = reason;
    emit focusReasonChanged();
}

// The flickable

void QQuickTextArea::setFlickable(QQuickFlickable *flickable) {
    if (m_flickable == flickable)
        return;
    constexpr int types = QQuickItemChangeListener::Geometry | QQuickItemChangeListener::Destroyed;
    if (m_flickable)
        QQuickItemPrivate::get(m_flickable)->removeChangeListener(this, types);
    m_flickable = flickable;
    m_flickableItem = flickable;
    if (flickable) {
        QQuickItemPrivate::get(flickable)->addChangeListener(this, types);
        if (parentItem() != flickable->contentItem())
            setParentItem(flickable->contentItem());
    }
    // The background stays in place behind the flickable, which scrolls the text.
    if (m_background)
        m_background->setParentItem(flickable ? static_cast<QQuickItem *>(flickable) : this);
    updateFlickableSize();
    layoutParts();
}

void QQuickTextArea::attachToFlickable() {
    // Put in a Flickable's content, as a ScrollView does with its child, the area scrolls with that Flickable.
    QQuickItem *parent = parentItem();
    auto *flickable = parent ? qobject_cast<QQuickFlickable *>(parent->parentItem()) : nullptr;
    if (flickable && flickable->contentItem() != parent)
        flickable = nullptr;
    if (flickable != m_flickable && (flickable || (m_flickable && parent != m_flickable->contentItem())))
        setFlickable(flickable);
}

void QQuickTextArea::updateFlickableSize() {
    if (!m_flickable)
        return;
    // The area fills the width of the flickable and at least its height; the flickable scrolls the rest.
    const qreal w = m_wrapMode == NoWrap ? std::max(m_flickable->width(), implicitWidth()) : m_flickable->width();
    const qreal h = std::max(m_flickable->height(), implicitHeight());
    setSize(QSizeF(w, h));
    m_flickable->setContentWidth(w);
    m_flickable->setContentHeight(h);
}

void QQuickTextArea::ensureCursorVisible() {
    if (!m_flickable)
        return;
    const QRectF r = cursorRectangle();
    const qreal viewW = m_flickable->width();
    const qreal viewH = m_flickable->height();
    qreal cx = m_flickable->contentX();
    qreal cy = m_flickable->contentY();
    if (r.top() - topPadding() < cy)
        cy = std::max<qreal>(0, r.top() - topPadding());
    else if (r.bottom() + bottomPadding() > cy + viewH)
        cy = r.bottom() + bottomPadding() - viewH;
    if (r.left() - leftPadding() < cx)
        cx = std::max<qreal>(0, r.left() - leftPadding());
    else if (r.right() + rightPadding() > cx + viewW)
        cx = r.right() + rightPadding() - viewW;
    m_flickable->setContentX(cx);
    m_flickable->setContentY(cy);
}

// Layout

qreal QQuickTextArea::lineHeight() const { return QFontMetricsF(m_font).height(); }

void QQuickTextArea::relayout() {
    if (m_layingOut)
        return;
    m_layingOut = true;
    const QFontMetricsF fm(m_font);
    const int oldCount = lineCount();
    const qreal oldWidth = m_contentWidth;
    const qreal oldHeight = contentHeight();
    // Wrapping needs a width set on the item, or one given by a flickable.
    const bool hasWidth = widthValid() || m_flickable;
    const qreal width = hasWidth ? std::max<qreal>(1, this->width() - leftPadding() - rightPadding()) : -1;
    const bool wrap = m_wrapMode != NoWrap && width > 0;
    m_lines.clear();
    m_contentWidth = 0;
    const auto total = static_cast<qsizetype>(m_text.size());
    qsizetype paragraph = 0;
    while (paragraph <= total) {
        qsizetype end = m_text.indexOf(u'\n', paragraph);
        if (end < 0)
            end = total;
        qsizetype s = paragraph;
        if (!wrap || fm.horizontalAdvance(m_text.mid(paragraph, end - paragraph)) <= width) {
            m_lines.append(Line{static_cast<int>(s), static_cast<int>(end - s), true});
        } else {
            while (s < end) {
                if (fm.horizontalAdvance(withoutTrailingSpace(m_text.mid(s, end - s))) <= width) {
                    m_lines.append(Line{static_cast<int>(s), static_cast<int>(end - s), true});
                    s = end;
                    break;
                }
                const qsizetype n = fittingLength(fm, m_text, s, end, width);
                qsizetype cut = s + n;
                if (m_wrapMode != WrapAnywhere) {
                    // The last space that fits ends the line, with the spaces after it.
                    qsizetype space = -1;
                    for (qsizetype k = std::min(cut, end - 1); k > s; --k)
                        if (m_text.at(k).isSpace()) {
                            space = k;
                            break;
                        }
                    if (space > s) {
                        cut = space + 1;
                    } else if (m_wrapMode == WordWrap) {
                        // A word wider than the line stays whole and overflows it.
                        cut = s + n;
                        while (cut < end && !m_text.at(cut).isSpace())
                            ++cut;
                        if (cut < end)
                            ++cut;
                    }
                }
                while (cut < end && m_text.at(cut).isSpace())
                    ++cut;
                m_lines.append(Line{static_cast<int>(s), static_cast<int>(cut - s), cut >= end});
                s = cut;
            }
        }
        paragraph = end + 1;
    }
    for (const Line &line : std::as_const(m_lines))
        m_contentWidth =
            std::max(m_contentWidth, fm.horizontalAdvance(withoutTrailingSpace(m_text.mid(line.start, line.length))));
    m_layingOut = false;
    updateImplicitSize();
    layoutParts();
    update();
    if (oldCount != lineCount())
        emit lineCountChanged();
    if (!qFuzzyCompare(1 + oldWidth, 1 + m_contentWidth) || !qFuzzyCompare(1 + oldHeight, 1 + contentHeight()))
        emit contentSizeChanged();
}

void QQuickTextArea::updateImplicitSize() {
    qreal w = m_contentWidth + leftPadding() + rightPadding();
    qreal h = contentHeight() + topPadding() + bottomPadding();
    if (m_placeholderItem && !m_placeholder.isEmpty()) {
        w = std::max(w, m_placeholderItem->implicitWidth() + leftPadding() + rightPadding());
        h = std::max(h, m_placeholderItem->implicitHeight() + topPadding() + bottomPadding());
    }
    // A background in a flickable stays with the flickable, and does not size the text.
    if (m_background && !m_flickable) {
        w = std::max(w, m_background->implicitWidth());
        h = std::max(h, m_background->implicitHeight());
    }
    setImplicitSize(std::ceil(w), std::ceil(h));
    updateFlickableSize();
}

void QQuickTextArea::layoutParts() {
    if (m_background) {
        if (m_flickable) {
            m_background->setPosition(QPointF());
            m_background->setSize(m_flickable->size());
        } else {
            m_background->setPosition(QPointF());
            m_background->setSize(size());
        }
    }
    if (m_placeholderItem) {
        m_placeholderItem->setPosition(QPointF(leftPadding(), topPadding()));
        m_placeholderItem->setSize(QSizeF(std::max<qreal>(0, width() - leftPadding() - rightPadding()),
                                          std::max<qreal>(0, height() - topPadding() - bottomPadding())));
    }
}

void QQuickTextArea::updatePlaceholder() {
    if (!m_placeholderItem)
        return;
    m_placeholderItem->setText(m_placeholder);
    m_placeholderItem->setVisible(!m_placeholder.isEmpty() && m_text.isEmpty());
}

int QQuickTextArea::lineOf(int position) const {
    for (qsizetype i = 0; i < m_lines.size(); ++i) {
        const Line &line = m_lines.at(i);
        if (position < line.start)
            continue;
        if (position < line.start + line.length || (position == line.start + line.length && line.paragraphEnd))
            return static_cast<int>(i);
    }
    return m_lines.isEmpty() ? 0 : static_cast<int>(m_lines.size() - 1);
}

qreal QQuickTextArea::lineX(int line) const {
    const Line l = m_lines.value(line);
    const qreal avail = width() - leftPadding() - rightPadding();
    const qreal w = QFontMetricsF(m_font).horizontalAdvance(withoutTrailingSpace(m_text.mid(l.start, l.length)));
    if (m_hAlign == QQuickText::AlignRight)
        return leftPadding() + std::max<qreal>(0, avail - w);
    if (m_hAlign == QQuickText::AlignHCenter)
        return leftPadding() + std::max<qreal>(0, (avail - w) / 2);
    return leftPadding();
}

qreal QQuickTextArea::lineY(int line) const {
    const qreal avail = height() - topPadding() - bottomPadding();
    qreal top = topPadding();
    if (m_vAlign == QQuickText::AlignBottom)
        top += std::max<qreal>(0, avail - contentHeight());
    else if (m_vAlign == QQuickText::AlignVCenter)
        top += std::max<qreal>(0, (avail - contentHeight()) / 2);
    return top + line * lineHeight();
}

qreal QQuickTextArea::xOfPosition(int position) const {
    const int line = lineOf(position);
    const Line l = m_lines.value(line);
    return lineX(line) +
           QFontMetricsF(m_font).horizontalAdvance(m_text.mid(l.start, std::clamp(position - l.start, 0, l.length)));
}

int QQuickTextArea::positionInLine(int line, qreal x) const {
    const Line l = m_lines.value(line);
    const QFontMetricsF fm(m_font);
    const qreal local = x - lineX(line);
    // A wrapped line's last position is the next line's first: the cursor stops before the spaces it ends with.
    int last = l.length;
    if (!l.paragraphEnd && last > 0)
        --last;
    int best = 0;
    qreal bestDistance = std::abs(local);
    for (int i = 1; i <= last; ++i) {
        const qreal distance = std::abs(local - fm.horizontalAdvance(m_text.mid(l.start, i)));
        if (distance < bestDistance) {
            bestDistance = distance;
            best = i;
        }
    }
    return l.start + best;
}

int QQuickTextArea::positionAt(qreal x, qreal y) const {
    if (m_lines.isEmpty())
        return 0;
    const auto line = static_cast<int>(std::floor((y - lineY(0)) / lineHeight()));
    return positionInLine(std::clamp(line, 0, lineCount() - 1), x);
}

QRectF QQuickTextArea::positionToRectangle(int position) const {
    position = std::clamp(position, 0, length());
    return QRectF(xOfPosition(position), lineY(lineOf(position)), 1, lineHeight());
}

QRectF QQuickTextArea::cursorRectangle() const { return positionToRectangle(m_cursor); }

int QQuickTextArea::visibleLines() const {
    const qreal h = m_flickable ? m_flickable->height() : height() - topPadding() - bottomPadding();
    return std::max(1, static_cast<int>(std::floor(h / lineHeight())));
}

int QQuickTextArea::wordStart(int position) const {
    int p = std::clamp(position, 0, length());
    while (p > 0 && !isWordChar(m_text.at(p - 1)))
        --p;
    while (p > 0 && isWordChar(m_text.at(p - 1)))
        --p;
    return p;
}

int QQuickTextArea::wordEnd(int position) const {
    int p = std::clamp(position, 0, length());
    while (p < length() && !isWordChar(m_text.at(p)))
        ++p;
    while (p < length() && isWordChar(m_text.at(p)))
        ++p;
    return p;
}

// Editing

QString QQuickTextArea::selectedText() const { return m_text.mid(selectionStart(), selectionEnd() - selectionStart()); }

QString QQuickTextArea::getText(int start, int end) const {
    if (start > end)
        std::swap(start, end);
    start = std::clamp(start, 0, length());
    end = std::clamp(end, 0, length());
    return m_text.mid(start, end - start);
}

void QQuickTextArea::emitSelectionChanges(int oldStart, int oldEnd, int oldCursor) {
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

void QQuickTextArea::moveCursor(int position, bool select, bool keepX) {
    position = std::clamp(position, 0, length());
    const int oldStart = selectionStart();
    const int oldEnd = selectionEnd();
    const int oldCursor = m_cursor;
    m_cursor = position;
    if (!select)
        m_anchor = position;
    if (!keepX)
        m_preferredX = -1;
    update();
    emitSelectionChanges(oldStart, oldEnd, oldCursor);
    ensureCursorVisible();
}

void QQuickTextArea::applyText(const QString &text) {
    m_text = text;
    relayout();
    updatePlaceholder();
    emit textChanged();
}

void QQuickTextArea::pushUndo(EditKind kind) {
    // Characters typed one after another undo together, up to a new line.
    const bool merge = kind == EditKind::Typing && m_lastEdit == EditKind::Typing && !m_undo.isEmpty();
    m_lastEdit = kind;
    const bool couldUndo = canUndo();
    const bool couldRedo = canRedo();
    m_redo.clear();
    if (!merge) {
        m_undo.append(State{m_text, m_cursor, m_anchor});
        if (m_undo.size() > undoLimit)
            m_undo.removeFirst();
    }
    if (couldUndo != canUndo())
        emit canUndoChanged();
    if (couldRedo != canRedo())
        emit canRedoChanged();
}

void QQuickTextArea::replaceSelection(const QString &text, EditKind kind) {
    const int start = selectionStart();
    const int end = selectionEnd();
    if (start == end && text.isEmpty())
        return;
    // A new line, or a selection replaced, ends a run of typing.
    if (kind == EditKind::Typing && (start != end || text.contains(u'\n')))
        kind = EditKind::Other;
    pushUndo(kind);
    if (text.contains(u'\n'))
        m_lastEdit = EditKind::Other;
    const int oldStart = start;
    const int oldEnd = end;
    const int oldCursor = m_cursor;
    QString t = m_text;
    t.replace(start, end - start, text);
    m_cursor = m_anchor = start + static_cast<int>(text.size());
    m_preferredX = -1;
    applyText(t);
    emitSelectionChanges(oldStart, oldEnd, oldCursor);
    ensureCursorVisible();
}

void QQuickTextArea::restore(const State &state) {
    const int oldStart = selectionStart();
    const int oldEnd = selectionEnd();
    const int oldCursor = m_cursor;
    m_cursor = std::clamp(state.cursor, 0, static_cast<int>(state.text.size()));
    m_anchor = std::clamp(state.anchor, 0, static_cast<int>(state.text.size()));
    if (state.text != m_text)
        applyText(state.text);
    emitSelectionChanges(oldStart, oldEnd, oldCursor);
    ensureCursorVisible();
}

void QQuickTextArea::undo() {
    if (m_undo.isEmpty())
        return;
    const bool couldRedo = canRedo();
    m_redo.append(State{m_text, m_cursor, m_anchor});
    const State state = m_undo.takeLast();
    m_lastEdit = EditKind::Other;
    restore(state);
    if (!canUndo())
        emit canUndoChanged();
    if (!couldRedo)
        emit canRedoChanged();
}

void QQuickTextArea::redo() {
    if (m_redo.isEmpty())
        return;
    const bool couldUndo = canUndo();
    m_undo.append(State{m_text, m_cursor, m_anchor});
    const State state = m_redo.takeLast();
    m_lastEdit = EditKind::Other;
    restore(state);
    if (!couldUndo)
        emit canUndoChanged();
    if (!canRedo())
        emit canRedoChanged();
}

void QQuickTextArea::append(const QString &text) {
    // The text goes on a line of its own after the last, as in Qt.
    QString added = text;
    if (!m_text.isEmpty())
        added.prepend(u'\n');
    insert(length(), added);
}

void QQuickTextArea::insert(int position, const QString &text) {
    if (text.isEmpty())
        return;
    // Inserting keeps the cursor and the selection where they are in the text.
    const int pos = std::clamp(position, 0, length());
    const auto n = static_cast<int>(text.size());
    pushUndo(EditKind::Other);
    const int oldStart = selectionStart();
    const int oldEnd = selectionEnd();
    const int oldCursor = m_cursor;
    if (m_cursor >= pos)
        m_cursor += n;
    if (m_anchor >= pos)
        m_anchor += n;
    QString t = m_text;
    t.insert(pos, text);
    applyText(t);
    emitSelectionChanges(oldStart, oldEnd, oldCursor);
}

void QQuickTextArea::remove(int start, int end) {
    if (start > end)
        std::swap(start, end);
    start = std::clamp(start, 0, length());
    end = std::clamp(end, 0, length());
    if (start == end)
        return;
    pushUndo(EditKind::Other);
    const int oldStart = selectionStart();
    const int oldEnd = selectionEnd();
    const int oldCursor = m_cursor;
    const auto shift = [start, end](int p) { return p <= start ? p : (p >= end ? p - (end - start) : start); };
    m_cursor = shift(m_cursor);
    m_anchor = shift(m_anchor);
    QString t = m_text;
    t.remove(start, end - start);
    applyText(t);
    emitSelectionChanges(oldStart, oldEnd, oldCursor);
}

void QQuickTextArea::clear() {
    if (m_text.isEmpty())
        return;
    const int oldStart = selectionStart();
    const int oldEnd = selectionEnd();
    const int oldCursor = m_cursor;
    pushUndo(EditKind::Other);
    m_cursor = m_anchor = 0;
    applyText(QString());
    emitSelectionChanges(oldStart, oldEnd, oldCursor);
}

void QQuickTextArea::select(int start, int end) {
    m_anchor = std::clamp(start, 0, length());
    moveCursor(end, true);
}

void QQuickTextArea::selectAll() {
    m_anchor = 0;
    moveCursor(length(), true);
}

void QQuickTextArea::selectWord() {
    int start = m_cursor;
    int end = m_cursor;
    while (start > 0 && isWordChar(m_text.at(start - 1)))
        --start;
    while (end < length() && isWordChar(m_text.at(end)))
        ++end;
    select(start, end);
}

void QQuickTextArea::deselect() { moveCursor(m_cursor, false); }

void QQuickTextArea::moveCursorSelection(int position, int mode) {
    position = std::clamp(position, 0, length());
    if (mode != SelectWords) {
        moveCursor(position, true);
        return;
    }
    // Whole words: the anchor moves to the edge of its word away from the cursor, the cursor to that of its own.
    if (position >= m_anchor) {
        m_anchor = wordStart(std::min(m_anchor + 1, length()));
        moveCursor(position < length() && isWordChar(m_text.at(position)) ? wordEnd(position) : position, true);
    } else {
        m_anchor = m_anchor > 0 && isWordChar(m_text.at(m_anchor - 1)) ? wordEnd(m_anchor - 1) : m_anchor;
        moveCursor(position > 0 && isWordChar(m_text.at(position - 1)) ? wordStart(position) : position, true);
    }
}

void QQuickTextArea::copy() {
    if (selectionStart() == selectionEnd())
        return;
    if (QClipboard *cb = QGuiApplication::clipboard())
        cb->setText(selectedText());
}

void QQuickTextArea::cut() {
    if (m_readOnly || selectionStart() == selectionEnd())
        return;
    copy();
    replaceSelection(QString(), EditKind::Other);
}

void QQuickTextArea::paste() {
    if (m_readOnly)
        return;
    if (QClipboard *cb = QGuiApplication::clipboard()) {
        QString text = cb->text();
        text.replace(QStringLiteral("\r\n"), QStringLiteral("\n"));
        text.replace(u'\r', u'\n');
        replaceSelection(text, EditKind::Other);
    }
}

// Events

QVariant QQuickTextArea::inputMethodQuery(Qt::InputMethodQuery query) const {
    switch (query) {
    case Qt::ImEnabled:
        return !m_readOnly && isEnabled();
    case Qt::ImCursorPosition:
        return m_cursor;
    case Qt::ImSurroundingText:
        return m_text;
    case Qt::ImCurrentSelection:
        return selectedText();
    case Qt::ImAnchorPosition:
        return m_anchor;
    case Qt::ImCursorRectangle:
        return cursorRectangle();
    case Qt::ImHints:
        return static_cast<int>(Qt::ImhMultiLine);
    default:
        return QQuickItem::inputMethodQuery(query);
    }
}

void QQuickTextArea::inputMethodEvent(QInputMethodEvent *event) {
    if (m_readOnly) {
        event->ignore();
        return;
    }
    if (event->replacementLength() > 0) {
        m_anchor = std::clamp(m_cursor + event->replacementStart(), 0, length());
        m_cursor = std::clamp(m_anchor + event->replacementLength(), 0, length());
    }
    if (!event->commitString().isEmpty() || event->replacementLength() > 0)
        replaceSelection(event->commitString(), EditKind::Typing);
    event->accept();
}

void QQuickTextArea::keyPressEvent(QKeyEvent *event) {
    const bool shift = (event->modifiers() & Qt::ShiftModifier) && m_selectByKeyboard;
    const bool control = event->modifiers() & (Qt::ControlModifier | Qt::MetaModifier);
    const bool hasSelection = selectionStart() != selectionEnd();
    const int line = lineOf(m_cursor);
    const auto moveByLines = [this, shift](int lines) {
        const int from = lineOf(m_cursor);
        const int to = std::clamp(from + lines, 0, lineCount() - 1);
        if (m_preferredX < 0)
            m_preferredX = xOfPosition(m_cursor);
        int target = positionInLine(to, m_preferredX);
        // Up from the first line goes to the start, down from the last to the end, as in Qt.
        if (from + lines < 0)
            target = 0;
        else if (from + lines >= lineCount())
            target = length();
        moveCursor(target, shift, true);
    };
    switch (event->key()) {
    case Qt::Key_Left:
        if (control)
            moveCursor(wordStart(m_cursor), shift);
        else
            moveCursor(!shift && hasSelection ? selectionStart() : m_cursor - 1, shift);
        break;
    case Qt::Key_Right:
        if (control)
            moveCursor(wordEnd(m_cursor), shift);
        else
            moveCursor(!shift && hasSelection ? selectionEnd() : m_cursor + 1, shift);
        break;
    case Qt::Key_Up:
        moveByLines(-1);
        break;
    case Qt::Key_Down:
        moveByLines(1);
        break;
    case Qt::Key_PageUp:
        moveByLines(-visibleLines());
        break;
    case Qt::Key_PageDown:
        moveByLines(visibleLines());
        break;
    case Qt::Key_Home:
        if (control) {
            moveCursor(0, shift);
        } else {
            const Line l = m_lines.value(line);
            moveCursor(l.start, shift);
        }
        break;
    case Qt::Key_End:
        if (control) {
            moveCursor(length(), shift);
        } else {
            const Line l = m_lines.value(line);
            // A wrapped line ends before its last space, whose end is the start of the next line.
            moveCursor(l.start + (l.paragraphEnd || l.length == 0 ? l.length : l.length - 1), shift);
        }
        break;
    case Qt::Key_Backspace:
        if (m_readOnly)
            break;
        if (!hasSelection)
            m_anchor = control ? wordStart(m_cursor) : std::max(0, m_cursor - 1);
        replaceSelection(QString(), EditKind::Other);
        break;
    case Qt::Key_Delete:
        if (m_readOnly)
            break;
        if (!hasSelection)
            m_anchor = control ? wordEnd(m_cursor) : std::min(length(), m_cursor + 1);
        replaceSelection(QString(), EditKind::Other);
        break;
    case Qt::Key_Return:
    case Qt::Key_Enter:
        if (m_readOnly) {
            event->ignore();
            return;
        }
        replaceSelection(QStringLiteral("\n"), EditKind::Other);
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
        } else if (control && (event->key() == Qt::Key_Y ||
                               (event->key() == Qt::Key_Z && (event->modifiers() & Qt::ShiftModifier)))) {
            if (!m_readOnly)
                redo();
        } else if (control && event->key() == Qt::Key_Z) {
            if (!m_readOnly)
                undo();
        } else if (!m_readOnly && !control && !event->text().isEmpty() && event->text().at(0).isPrint()) {
            replaceSelection(event->text(), EditKind::Typing);
        } else {
            event->ignore();
            return;
        }
        break;
    }
    event->accept();
}

void QQuickTextArea::mouseEventFor(QMouseEvent *event, bool isClick, bool wasHeld) {
    m_mouseEvent.reset(event->position().x(), event->position().y(), event->button(), event->buttons(),
                       event->modifiers(), isClick, wasHeld);
}

void QQuickTextArea::mousePressEvent(QMouseEvent *event) {
    if (m_focusOnPress && !hasActiveFocus())
        forceActiveFocus(Qt::MouseFocusReason);
    m_pressPos = event->position();
    m_mousePressed = true;
    m_held = false;
    const bool extend = (event->modifiers() & Qt::ShiftModifier) && m_selectByMouse;
    moveCursor(positionAt(event->position().x(), event->position().y()), extend);
    m_holdTimer.start();
    mouseEventFor(event, false, false);
    emit pressed(&m_mouseEvent);
    event->accept();
}

void QQuickTextArea::mouseMoveEvent(QMouseEvent *event) {
    if (!m_mousePressed) {
        event->ignore();
        return;
    }
    const int threshold = QGuiApplication::styleHints() ? QGuiApplication::styleHints()->startDragDistance() : 10;
    if ((event->position() - m_pressPos).manhattanLength() > threshold)
        m_holdTimer.stop();
    if (m_selectByMouse)
        moveCursor(positionAt(event->position().x(), event->position().y()), true);
    event->accept();
}

void QQuickTextArea::mouseReleaseEvent(QMouseEvent *event) {
    m_holdTimer.stop();
    if (!m_mousePressed) {
        event->ignore();
        return;
    }
    m_mousePressed = false;
    mouseEventFor(event, !m_held, m_held);
    emit released(&m_mouseEvent);
    event->accept();
}

void QQuickTextArea::mouseDoubleClickEvent(QMouseEvent *event) {
    if (m_selectByMouse) {
        moveCursor(positionAt(event->position().x(), event->position().y()), false);
        selectWord();
    }
    m_mousePressed = true;
    event->accept();
}

void QQuickTextArea::mouseUngrabEvent() {
    m_holdTimer.stop();
    m_mousePressed = false;
}

void QQuickTextArea::hoverEnterEvent(QHoverEvent *event) {
    if (!m_hovered) {
        m_hovered = true;
        emit hoveredChanged();
    }
    QQuickItem::hoverEnterEvent(event);
}

void QQuickTextArea::hoverLeaveEvent(QHoverEvent *event) {
    if (m_hovered) {
        m_hovered = false;
        emit hoveredChanged();
    }
    QQuickItem::hoverLeaveEvent(event);
}

void QQuickTextArea::focusInEvent(QFocusEvent *event) {
    setFocusReason(event->reason());
    setCursorVisible(true);
    QQuickItem::focusInEvent(event);
}

void QQuickTextArea::focusOutEvent(QFocusEvent *event) {
    setFocusReason(event->reason());
    setCursorVisible(false);
    if (!m_persistentSelection && selectionStart() != selectionEnd())
        deselect();
    emit editingFinished();
    QQuickItem::focusOutEvent(event);
}

void QQuickTextArea::geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) {
    QQuickItem::geometryChange(newGeometry, oldGeometry);
    if (!qFuzzyCompare(1 + newGeometry.width(), 1 + oldGeometry.width()) && m_wrapMode != NoWrap)
        relayout();
    layoutParts();
    update();
}

void QQuickTextArea::itemChange(ItemChange change, const ItemChangeData &value) {
    QQuickItem::itemChange(change, value);
    if (change == ItemParentHasChanged)
        attachToFlickable();
}

void QQuickTextArea::itemImplicitWidthChanged(QQuickItem *item) {
    if (item == m_background) {
        emit implicitBackgroundWidthChanged();
        updateImplicitSize();
    }
}

void QQuickTextArea::itemImplicitHeightChanged(QQuickItem *item) {
    if (item == m_background) {
        emit implicitBackgroundHeightChanged();
        updateImplicitSize();
    }
}

void QQuickTextArea::itemGeometryChanged(QQuickItem *item, const QRectF &oldGeometry) {
    Q_UNUSED(oldGeometry)
    if (item == m_flickableItem) {
        updateFlickableSize();
        layoutParts();
    }
}

void QQuickTextArea::itemDestroyed(QQuickItem *item) {
    if (item == m_background)
        m_background = nullptr;
    // The flickable is only an item while it is destroyed: it is compared as one.
    if (item == m_flickableItem) {
        m_flickable = nullptr;
        m_flickableItem = nullptr;
    }
}

QSGNode *QQuickTextArea::updatePaintNode(QSGNode *oldNode, UpdatePaintNodeData *) {
    auto *node = static_cast<QtQuickPrivate::FunctionNode *>(oldNode);
    if (!node)
        node = new QtQuickPrivate::FunctionNode(nullptr);
    struct Run {
        QPointF baseline;
        QString before;
        QString selected;
        QString after;
        QRectF selection;
    };
    const QFontMetricsF fm(m_font);
    const int s = selectionStart();
    const int e = selectionEnd();
    QList<Run> runs;
    for (int i = 0; i < lineCount(); ++i) {
        const Line &l = m_lines.at(i);
        const qreal x = lineX(i);
        const qreal y = lineY(i);
        const QString text = m_text.mid(l.start, l.length);
        const int a = std::clamp(s - l.start, 0, l.length);
        const int b = std::clamp(e - l.start, 0, l.length);
        Run run;
        run.baseline = QPointF(x, y + fm.ascent());
        run.before = text.left(a);
        run.selected = text.mid(a, b - a);
        run.after = text.mid(b);
        const qreal left = x + fm.horizontalAdvance(run.before);
        qreal right = left + fm.horizontalAdvance(run.selected);
        // A selection across the end of a line shows the line break as a space.
        if (e > l.start + l.length && s <= l.start + l.length && l.paragraphEnd && i + 1 < lineCount())
            right += fm.horizontalAdvance(u' ');
        run.selection = QRectF(left, y, right - left, fm.height());
        runs.append(run);
    }
    const QRectF clip(0, 0, width(), height());
    const QRectF cursorRect = cursorRectangle();
    const QFont font = m_font;
    const QColor color = m_color;
    const QColor selColor = m_selectionColor;
    const QColor selTextColor = m_selectedTextColor;
    const bool cursor = m_cursorVisible && hasActiveFocus() && !m_readOnly;
    node->setFunction([=](QPainter *p) {
        p->save();
        p->setClipRect(clip, Qt::IntersectClip);
        p->setFont(font);
        for (const Run &run : runs) {
            p->setPen(color);
            p->drawText(run.baseline, run.before);
            if (run.selection.width() > 0)
                p->fillRect(run.selection, selColor);
            if (!run.selected.isEmpty()) {
                p->setPen(selTextColor);
                p->drawText(QPointF(run.selection.left(), run.baseline.y()), run.selected);
                p->setPen(color);
            }
            const qreal afterX = run.selection.left() + QFontMetricsF(font).horizontalAdvance(run.selected);
            p->drawText(QPointF(afterX, run.baseline.y()), run.after);
        }
        if (cursor)
            p->fillRect(cursorRect, color);
        p->restore();
    });
    return node;
}

#include "moc_qquicktextarea_p.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
