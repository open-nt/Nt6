// MIT License - see LICENSE
#pragma once

#include "qquickitem_p.h"
#include "qquickmousearea_p.h"
#include "qquicktext_p.h"

#include <QtCore/qlist.h>
#include <QtCore/qpointer.h>
#include <QtCore/qtimer.h>

class QQuickFlickable;
class QQuickTextArea;

// TextArea.flickable, on a Flickable: the text area that it scrolls.
class QQuickTextAreaAttached : public QObject {
    Q_OBJECT
    Q_PROPERTY(QQuickTextArea *flickable READ flickable WRITE setFlickable NOTIFY flickableChanged)

public:
    explicit QQuickTextAreaAttached(QObject *parent = nullptr);
    ~QQuickTextAreaAttached() override;

    QQuickTextArea *flickable() const { return m_textArea; }
    void setFlickable(QQuickTextArea *textArea);

signals:
    void flickableChanged() { emitSignal(&QQuickTextAreaAttached::flickableChanged); }

private:
    QPointer<QQuickTextArea> m_textArea;
};

// TextArea: plain text in several lines, edited with the keyboard and the mouse, with a background and placeholder
// text. It keeps its own lines: rich text and TextEdit are not part of it.
class QQuickTextArea : public QQuickItem, public QQuickItemChangeListener {
    Q_OBJECT
    Q_PROPERTY(QString text READ text WRITE setText NOTIFY textChanged)
    Q_PROPERTY(int length READ length NOTIFY textChanged)
    Q_PROPERTY(int lineCount READ lineCount NOTIFY lineCountChanged)
    Q_PROPERTY(QFont font READ font WRITE setFont NOTIFY fontChanged)
    Q_PROPERTY(QColor color READ color WRITE setColor NOTIFY colorChanged)
    Q_PROPERTY(QColor selectionColor READ selectionColor WRITE setSelectionColor NOTIFY selectionColorChanged)
    Q_PROPERTY(
        QColor selectedTextColor READ selectedTextColor WRITE setSelectedTextColor NOTIFY selectedTextColorChanged)
    Q_PROPERTY(QQuickText::HAlignment horizontalAlignment READ hAlign WRITE setHAlign NOTIFY horizontalAlignmentChanged)
    Q_PROPERTY(QQuickText::VAlignment verticalAlignment READ vAlign WRITE setVAlign NOTIFY verticalAlignmentChanged)
    Q_PROPERTY(WrapMode wrapMode READ wrapMode WRITE setWrapMode NOTIFY wrapModeChanged)
    Q_PROPERTY(TextFormat textFormat READ textFormat WRITE setTextFormat NOTIFY textFormatChanged)
    Q_PROPERTY(bool readOnly READ isReadOnly WRITE setReadOnly NOTIFY readOnlyChanged)
    Q_PROPERTY(bool selectByMouse READ selectByMouse WRITE setSelectByMouse NOTIFY selectByMouseChanged)
    Q_PROPERTY(bool selectByKeyboard READ selectByKeyboard WRITE setSelectByKeyboard NOTIFY selectByKeyboardChanged)
    Q_PROPERTY(bool persistentSelection READ persistentSelection WRITE setPersistentSelection NOTIFY
                   persistentSelectionChanged)
    Q_PROPERTY(bool activeFocusOnPress READ focusOnPress WRITE setFocusOnPress NOTIFY activeFocusOnPressChanged)
    Q_PROPERTY(int cursorPosition READ cursorPosition WRITE setCursorPosition NOTIFY cursorPositionChanged)
    Q_PROPERTY(bool cursorVisible READ isCursorVisible WRITE setCursorVisible NOTIFY cursorVisibleChanged)
    Q_PROPERTY(QRectF cursorRectangle READ cursorRectangle NOTIFY cursorRectangleChanged)
    Q_PROPERTY(int selectionStart READ selectionStart NOTIFY selectionStartChanged)
    Q_PROPERTY(int selectionEnd READ selectionEnd NOTIFY selectionEndChanged)
    Q_PROPERTY(QString selectedText READ selectedText NOTIFY selectedTextChanged)
    Q_PROPERTY(bool canUndo READ canUndo NOTIFY canUndoChanged)
    Q_PROPERTY(bool canRedo READ canRedo NOTIFY canRedoChanged)
    Q_PROPERTY(bool canPaste READ canPaste NOTIFY canPasteChanged)
    Q_PROPERTY(qreal contentWidth READ contentWidth NOTIFY contentSizeChanged)
    Q_PROPERTY(qreal contentHeight READ contentHeight NOTIFY contentSizeChanged)
    Q_PROPERTY(qreal padding READ padding WRITE setPadding RESET resetPadding NOTIFY paddingChanged)
    Q_PROPERTY(qreal topPadding READ topPadding WRITE setTopPadding RESET resetTopPadding NOTIFY topPaddingChanged)
    Q_PROPERTY(qreal leftPadding READ leftPadding WRITE setLeftPadding RESET resetLeftPadding NOTIFY leftPaddingChanged)
    Q_PROPERTY(
        qreal rightPadding READ rightPadding WRITE setRightPadding RESET resetRightPadding NOTIFY rightPaddingChanged)
    Q_PROPERTY(qreal bottomPadding READ bottomPadding WRITE setBottomPadding RESET resetBottomPadding NOTIFY
                   bottomPaddingChanged)
    Q_PROPERTY(QString placeholderText READ placeholderText WRITE setPlaceholderText NOTIFY placeholderTextChanged)
    Q_PROPERTY(QColor placeholderTextColor READ placeholderTextColor WRITE setPlaceholderTextColor NOTIFY
                   placeholderTextColorChanged)
    Q_PROPERTY(QQuickItem *background READ background WRITE setBackground NOTIFY backgroundChanged)
    Q_PROPERTY(qreal implicitBackgroundWidth READ implicitBackgroundWidth NOTIFY implicitBackgroundWidthChanged)
    Q_PROPERTY(qreal implicitBackgroundHeight READ implicitBackgroundHeight NOTIFY implicitBackgroundHeightChanged)
    Q_PROPERTY(bool hovered READ isHovered NOTIFY hoveredChanged)
    Q_PROPERTY(bool hoverEnabled READ hoverEnabled WRITE setHoverEnabled NOTIFY hoverEnabledChanged)
    Q_PROPERTY(Qt::FocusReason focusReason READ focusReason WRITE setFocusReason NOTIFY focusReasonChanged)

public:
    enum WrapMode { NoWrap = 0, WordWrap = 1, WrapAnywhere = 3, WrapAtWordBoundaryOrAnywhere = 4, Wrap = 4 };
    Q_ENUM(WrapMode)
    enum TextFormat { PlainText = 0, RichText = 1, AutoText = 2, MarkdownText = 3 };
    Q_ENUM(TextFormat)
    enum SelectionMode { SelectCharacters, SelectWords };
    Q_ENUM(SelectionMode)

    explicit QQuickTextArea(QQuickItem *parent = nullptr);
    ~QQuickTextArea() override;

    static QQuickTextAreaAttached *qmlAttachedProperties(QObject *object);

    QString text() const { return m_text; }
    void setText(const QString &text);
    int length() const { return static_cast<int>(m_text.size()); }
    int lineCount() const { return static_cast<int>(m_lines.size()); }
    QFont font() const { return m_font; }
    void setFont(const QFont &font);
    QColor color() const { return m_color; }
    void setColor(const QColor &color);
    QColor selectionColor() const { return m_selectionColor; }
    void setSelectionColor(const QColor &color);
    QColor selectedTextColor() const { return m_selectedTextColor; }
    void setSelectedTextColor(const QColor &color);
    QQuickText::HAlignment hAlign() const { return m_hAlign; }
    void setHAlign(QQuickText::HAlignment align);
    QQuickText::VAlignment vAlign() const { return m_vAlign; }
    void setVAlign(QQuickText::VAlignment align);
    WrapMode wrapMode() const { return m_wrapMode; }
    void setWrapMode(WrapMode mode);
    TextFormat textFormat() const { return m_textFormat; }
    void setTextFormat(TextFormat format);
    bool isReadOnly() const { return m_readOnly; }
    void setReadOnly(bool readOnly);
    bool selectByMouse() const { return m_selectByMouse; }
    void setSelectByMouse(bool select);
    bool selectByKeyboard() const { return m_selectByKeyboard; }
    void setSelectByKeyboard(bool select);
    bool persistentSelection() const { return m_persistentSelection; }
    void setPersistentSelection(bool persistent);
    bool focusOnPress() const { return m_focusOnPress; }
    void setFocusOnPress(bool focusOnPress);
    int cursorPosition() const { return m_cursor; }
    void setCursorPosition(int position);
    bool isCursorVisible() const { return m_cursorVisible; }
    void setCursorVisible(bool visible);
    QRectF cursorRectangle() const;
    int selectionStart() const { return std::min(m_cursor, m_anchor); }
    int selectionEnd() const { return std::max(m_cursor, m_anchor); }
    QString selectedText() const;
    bool canUndo() const { return !m_undo.isEmpty(); }
    bool canRedo() const { return !m_redo.isEmpty(); }
    bool canPaste() const;
    qreal contentWidth() const { return m_contentWidth; }
    qreal contentHeight() const;
    qreal padding() const { return m_padding; }
    void setPadding(qreal padding);
    void resetPadding();
    qreal topPadding() const { return m_topPadding >= 0 ? m_topPadding : m_padding; }
    void setTopPadding(qreal padding);
    void resetTopPadding();
    qreal leftPadding() const { return m_leftPadding >= 0 ? m_leftPadding : m_padding; }
    void setLeftPadding(qreal padding);
    void resetLeftPadding();
    qreal rightPadding() const { return m_rightPadding >= 0 ? m_rightPadding : m_padding; }
    void setRightPadding(qreal padding);
    void resetRightPadding();
    qreal bottomPadding() const { return m_bottomPadding >= 0 ? m_bottomPadding : m_padding; }
    void setBottomPadding(qreal padding);
    void resetBottomPadding();
    QString placeholderText() const { return m_placeholder; }
    void setPlaceholderText(const QString &text);
    QColor placeholderTextColor() const { return m_placeholderColor; }
    void setPlaceholderTextColor(const QColor &color);
    QQuickItem *background() const { return m_background; }
    void setBackground(QQuickItem *background);
    qreal implicitBackgroundWidth() const { return m_background ? m_background->implicitWidth() : 0; }
    qreal implicitBackgroundHeight() const { return m_background ? m_background->implicitHeight() : 0; }
    bool isHovered() const { return m_hovered; }
    bool hoverEnabled() const { return acceptHoverEvents(); }
    void setHoverEnabled(bool enabled);
    Qt::FocusReason focusReason() const { return m_focusReason; }
    void setFocusReason(Qt::FocusReason reason);

    // The Flickable that scrolls the text area: that of TextArea.flickable, or the one it was put in, as by a
    // ScrollView.
    QQuickFlickable *flickable() const { return m_flickable; }
    void setFlickable(QQuickFlickable *flickable);

    QVariant inputMethodQuery(Qt::InputMethodQuery query) const override;

    Q_INVOKABLE void append(const QString &text);
    Q_INVOKABLE void insert(int position, const QString &text);
    Q_INVOKABLE void remove(int start, int end);
    Q_INVOKABLE void clear();
    Q_INVOKABLE void select(int start, int end);
    Q_INVOKABLE void selectAll();
    Q_INVOKABLE void selectWord();
    Q_INVOKABLE void deselect();
    Q_INVOKABLE void copy();
    Q_INVOKABLE void cut();
    Q_INVOKABLE void paste();
    Q_INVOKABLE void undo();
    Q_INVOKABLE void redo();
    Q_INVOKABLE QString getText(int start, int end) const;
    Q_INVOKABLE int positionAt(qreal x, qreal y) const;
    Q_INVOKABLE QRectF positionToRectangle(int position) const;
    Q_INVOKABLE void moveCursorSelection(int position, int mode = SelectCharacters);

signals:
    void textChanged() { emitSignal(&QQuickTextArea::textChanged); }
    void lineCountChanged() { emitSignal(&QQuickTextArea::lineCountChanged); }
    void fontChanged(const QFont &font) { emitSignal(&QQuickTextArea::fontChanged, font); }
    void colorChanged() { emitSignal(&QQuickTextArea::colorChanged); }
    void selectionColorChanged() { emitSignal(&QQuickTextArea::selectionColorChanged); }
    void selectedTextColorChanged() { emitSignal(&QQuickTextArea::selectedTextColorChanged); }
    void horizontalAlignmentChanged(QQuickText::HAlignment alignment) {
        emitSignal(&QQuickTextArea::horizontalAlignmentChanged, alignment);
    }
    void verticalAlignmentChanged(QQuickText::VAlignment alignment) {
        emitSignal(&QQuickTextArea::verticalAlignmentChanged, alignment);
    }
    void wrapModeChanged() { emitSignal(&QQuickTextArea::wrapModeChanged); }
    void textFormatChanged(QQuickTextArea::TextFormat textFormat) {
        emitSignal(&QQuickTextArea::textFormatChanged, textFormat);
    }
    void readOnlyChanged(bool isReadOnly) { emitSignal(&QQuickTextArea::readOnlyChanged, isReadOnly); }
    void selectByMouseChanged(bool selectByMouse) { emitSignal(&QQuickTextArea::selectByMouseChanged, selectByMouse); }
    void selectByKeyboardChanged(bool selectByKeyboard) {
        emitSignal(&QQuickTextArea::selectByKeyboardChanged, selectByKeyboard);
    }
    void persistentSelectionChanged() { emitSignal(&QQuickTextArea::persistentSelectionChanged); }
    void activeFocusOnPressChanged(bool activeFocusOnPressed) {
        emitSignal(&QQuickTextArea::activeFocusOnPressChanged, activeFocusOnPressed);
    }
    void cursorPositionChanged() { emitSignal(&QQuickTextArea::cursorPositionChanged); }
    void cursorVisibleChanged(bool isCursorVisible) {
        emitSignal(&QQuickTextArea::cursorVisibleChanged, isCursorVisible);
    }
    void cursorRectangleChanged() { emitSignal(&QQuickTextArea::cursorRectangleChanged); }
    void selectionStartChanged() { emitSignal(&QQuickTextArea::selectionStartChanged); }
    void selectionEndChanged() { emitSignal(&QQuickTextArea::selectionEndChanged); }
    void selectedTextChanged() { emitSignal(&QQuickTextArea::selectedTextChanged); }
    void canUndoChanged() { emitSignal(&QQuickTextArea::canUndoChanged); }
    void canRedoChanged() { emitSignal(&QQuickTextArea::canRedoChanged); }
    void canPasteChanged() { emitSignal(&QQuickTextArea::canPasteChanged); }
    void contentSizeChanged() { emitSignal(&QQuickTextArea::contentSizeChanged); }
    void paddingChanged() { emitSignal(&QQuickTextArea::paddingChanged); }
    void topPaddingChanged() { emitSignal(&QQuickTextArea::topPaddingChanged); }
    void leftPaddingChanged() { emitSignal(&QQuickTextArea::leftPaddingChanged); }
    void rightPaddingChanged() { emitSignal(&QQuickTextArea::rightPaddingChanged); }
    void bottomPaddingChanged() { emitSignal(&QQuickTextArea::bottomPaddingChanged); }
    void placeholderTextChanged() { emitSignal(&QQuickTextArea::placeholderTextChanged); }
    void placeholderTextColorChanged() { emitSignal(&QQuickTextArea::placeholderTextColorChanged); }
    void backgroundChanged() { emitSignal(&QQuickTextArea::backgroundChanged); }
    void implicitBackgroundWidthChanged() { emitSignal(&QQuickTextArea::implicitBackgroundWidthChanged); }
    void implicitBackgroundHeightChanged() { emitSignal(&QQuickTextArea::implicitBackgroundHeightChanged); }
    void hoveredChanged() { emitSignal(&QQuickTextArea::hoveredChanged); }
    void hoverEnabledChanged() { emitSignal(&QQuickTextArea::hoverEnabledChanged); }
    void focusReasonChanged() { emitSignal(&QQuickTextArea::focusReasonChanged); }
    void editingFinished() { emitSignal(&QQuickTextArea::editingFinished); }
    void pressed(QQuickMouseEvent *event) { emitSignal(&QQuickTextArea::pressed, event); }
    void released(QQuickMouseEvent *event) { emitSignal(&QQuickTextArea::released, event); }
    void pressAndHold(QQuickMouseEvent *event) { emitSignal(&QQuickTextArea::pressAndHold, event); }

protected:
    QSGNode *updatePaintNode(QSGNode *oldNode, UpdatePaintNodeData *data) override;
    void keyPressEvent(QKeyEvent *event) override;
    void inputMethodEvent(QInputMethodEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;
    void mouseUngrabEvent() override;
    void hoverEnterEvent(QHoverEvent *event) override;
    void hoverLeaveEvent(QHoverEvent *event) override;
    void focusInEvent(QFocusEvent *event) override;
    void focusOutEvent(QFocusEvent *event) override;
    void geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) override;
    void itemChange(ItemChange change, const ItemChangeData &value) override;
    void itemImplicitWidthChanged(QQuickItem *item) override;
    void itemImplicitHeightChanged(QQuickItem *item) override;
    void itemGeometryChanged(QQuickItem *item, const QRectF &oldGeometry) override;
    void itemDestroyed(QQuickItem *item) override;

private:
    // A line as drawn: `length` characters from `start`; a wrapped line keeps the spaces it ends with.
    struct Line {
        int start = 0;
        int length = 0;
        bool paragraphEnd = true; // the last line of a paragraph: the position after it is on it
    };
    // The text and the cursor before an edit, for undo and redo.
    struct State {
        QString text;
        int cursor = 0;
        int anchor = 0;
    };
    enum class EditKind { Other, Typing };

    void setSidePadding(qreal *member, qreal padding, void (QQuickTextArea::*changed)());
    void resetSidePadding(qreal *member, void (QQuickTextArea::*changed)());
    void relayout();
    void updateImplicitSize();
    void layoutParts();
    void updatePlaceholder();
    void moveCursor(int position, bool select, bool keepX = false);
    // Replaces the selection with `text`, as one step of undo; `kind` lets typing merge into one step.
    void replaceSelection(const QString &text, EditKind kind);
    void applyText(const QString &text);
    void pushUndo(EditKind kind);
    void restore(const State &state);
    void emitSelectionChanges(int oldStart, int oldEnd, int oldCursor);
    void ensureCursorVisible();
    void updateFlickableSize();
    void attachToFlickable();
    int lineOf(int position) const;
    qreal lineHeight() const;
    qreal lineX(int line) const;
    qreal lineY(int line) const;
    qreal xOfPosition(int position) const;
    int positionInLine(int line, qreal x) const;
    int wordStart(int position) const;
    int wordEnd(int position) const;
    int visibleLines() const;
    void mouseEventFor(QMouseEvent *event, bool isClick, bool wasHeld);

    QString m_text;
    QList<Line> m_lines;
    qreal m_contentWidth = 0;
    QFont m_font;
    QColor m_color;
    QColor m_selectionColor;
    QColor m_selectedTextColor;
    QQuickText::HAlignment m_hAlign = QQuickText::AlignLeft;
    QQuickText::VAlignment m_vAlign = QQuickText::AlignTop;
    WrapMode m_wrapMode = NoWrap;
    TextFormat m_textFormat = PlainText;
    bool m_readOnly = false;
    bool m_selectByMouse = true;
    bool m_selectByKeyboard = true;
    bool m_persistentSelection = false;
    bool m_focusOnPress = true;
    int m_cursor = 0;
    int m_anchor = 0;
    qreal m_preferredX = -1;
    bool m_cursorVisible = false;
    qreal m_padding = 8;
    qreal m_topPadding = -1;
    qreal m_leftPadding = -1;
    qreal m_rightPadding = -1;
    qreal m_bottomPadding = -1;
    QString m_placeholder;
    QColor m_placeholderColor;
    QPointer<QQuickText> m_placeholderItem;
    QPointer<QQuickItem> m_background;
    bool m_ownBackground = false;
    bool m_hovered = false;
    Qt::FocusReason m_focusReason = Qt::OtherFocusReason;
    QList<State> m_undo;
    QList<State> m_redo;
    EditKind m_lastEdit = EditKind::Other;
    QPointer<QQuickFlickable> m_flickable;
    QQuickItem *m_flickableItem = nullptr;
    QQuickMouseEvent m_mouseEvent;
    QTimer m_holdTimer;
    QPointF m_pressPos;
    bool m_held = false;
    bool m_mousePressed = false;
    bool m_layingOut = false;
};
