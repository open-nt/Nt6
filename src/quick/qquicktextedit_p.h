// MIT License - see LICENSE
#pragma once

#include <QtGui/qcolor.h>
#include <QtGui/qfont.h>
#include <QtGui/qtextcursor.h>
#include <QtGui/qtextdocument.h>
#include <QtQuick/qquickitem.h>

#include "qquicktext_p.h"

#include <memory>

class QQuickTextDocument;

// TextEdit: rich or plain text to edit, in a QTextDocument, over several lines.
class QQuickTextEdit : public QQuickItem {
    Q_OBJECT
    Q_PROPERTY(QString text READ text WRITE setText NOTIFY textChanged)
    Q_PROPERTY(TextFormat textFormat READ textFormat WRITE setTextFormat NOTIFY textFormatChanged)
    Q_PROPERTY(QFont font READ font WRITE setFont NOTIFY fontChanged)
    Q_PROPERTY(QColor color READ color WRITE setColor NOTIFY colorChanged)
    Q_PROPERTY(QColor selectionColor READ selectionColor WRITE setSelectionColor NOTIFY selectionColorChanged)
    Q_PROPERTY(
        QColor selectedTextColor READ selectedTextColor WRITE setSelectedTextColor NOTIFY selectedTextColorChanged)
    Q_PROPERTY(HAlignment horizontalAlignment READ hAlign WRITE setHAlign NOTIFY horizontalAlignmentChanged)
    Q_PROPERTY(VAlignment verticalAlignment READ vAlign WRITE setVAlign NOTIFY verticalAlignmentChanged)
    Q_PROPERTY(WrapMode wrapMode READ wrapMode WRITE setWrapMode NOTIFY wrapModeChanged)
    Q_PROPERTY(int lineCount READ lineCount NOTIFY lineCountChanged)
    Q_PROPERTY(int length READ length NOTIFY textChanged)
    Q_PROPERTY(qreal contentWidth READ contentWidth NOTIFY contentSizeChanged)
    Q_PROPERTY(qreal contentHeight READ contentHeight NOTIFY contentSizeChanged)
    Q_PROPERTY(qreal paintedWidth READ contentWidth NOTIFY contentSizeChanged)
    Q_PROPERTY(qreal paintedHeight READ contentHeight NOTIFY contentSizeChanged)
    Q_PROPERTY(bool readOnly READ isReadOnly WRITE setReadOnly NOTIFY readOnlyChanged)
    Q_PROPERTY(bool cursorVisible READ isCursorVisible WRITE setCursorVisible NOTIFY cursorVisibleChanged)
    Q_PROPERTY(int cursorPosition READ cursorPosition WRITE setCursorPosition NOTIFY cursorPositionChanged)
    Q_PROPERTY(QRectF cursorRectangle READ cursorRectangle NOTIFY cursorRectangleChanged)
    Q_PROPERTY(int selectionStart READ selectionStart NOTIFY selectionStartChanged)
    Q_PROPERTY(int selectionEnd READ selectionEnd NOTIFY selectionEndChanged)
    Q_PROPERTY(QString selectedText READ selectedText NOTIFY selectedTextChanged)
    Q_PROPERTY(bool activeFocusOnPress READ focusOnPress WRITE setFocusOnPress NOTIFY activeFocusOnPressChanged)
    Q_PROPERTY(bool persistentSelection READ persistentSelection WRITE setPersistentSelection NOTIFY
                   persistentSelectionChanged)
    Q_PROPERTY(qreal textMargin READ textMargin WRITE setTextMargin NOTIFY textMarginChanged)
    Q_PROPERTY(bool selectByMouse READ selectByMouse WRITE setSelectByMouse NOTIFY selectByMouseChanged)
    Q_PROPERTY(bool selectByKeyboard READ selectByKeyboard WRITE setSelectByKeyboard NOTIFY selectByKeyboardChanged)
    Q_PROPERTY(SelectionMode mouseSelectionMode READ mouseSelectionMode WRITE setMouseSelectionMode NOTIFY
                   mouseSelectionModeChanged)
    Q_PROPERTY(bool canPaste READ canPaste NOTIFY canPasteChanged)
    Q_PROPERTY(bool canUndo READ canUndo NOTIFY canUndoChanged)
    Q_PROPERTY(bool canRedo READ canRedo NOTIFY canRedoChanged)
    Q_PROPERTY(bool inputMethodComposing READ isInputMethodComposing NOTIFY inputMethodComposingChanged)
    Q_PROPERTY(QUrl baseUrl READ baseUrl WRITE setBaseUrl NOTIFY baseUrlChanged)
    Q_PROPERTY(QQuickTextDocument *textDocument READ textDocument CONSTANT)
    Q_PROPERTY(QString hoveredLink READ hoveredLink NOTIFY linkHovered)
    Q_PROPERTY(qreal padding READ padding WRITE setPadding NOTIFY paddingChanged)
    Q_PROPERTY(qreal leftPadding READ leftPadding WRITE setLeftPadding NOTIFY leftPaddingChanged)
    Q_PROPERTY(qreal rightPadding READ rightPadding WRITE setRightPadding NOTIFY rightPaddingChanged)
    Q_PROPERTY(qreal topPadding READ topPadding WRITE setTopPadding NOTIFY topPaddingChanged)
    Q_PROPERTY(qreal bottomPadding READ bottomPadding WRITE setBottomPadding NOTIFY bottomPaddingChanged)
    Q_PROPERTY(qreal tabStopDistance READ tabStopDistance WRITE setTabStopDistance NOTIFY tabStopDistanceChanged)
    Q_PROPERTY(bool overwriteMode READ overwriteMode WRITE setOverwriteMode NOTIFY overwriteModeChanged)
    Q_PROPERTY(QString preeditText READ preeditText NOTIFY preeditTextChanged)

public:
    enum HAlignment {
        AlignLeft = Qt::AlignLeft,
        AlignRight = Qt::AlignRight,
        AlignHCenter = Qt::AlignHCenter,
        AlignJustify = Qt::AlignJustify
    };
    Q_ENUM(HAlignment)
    enum VAlignment { AlignTop = Qt::AlignTop, AlignBottom = Qt::AlignBottom, AlignVCenter = Qt::AlignVCenter };
    Q_ENUM(VAlignment)
    enum TextFormat { PlainText = 0, RichText = 1, AutoText = 2, MarkdownText = 3, StyledText = 4 };
    Q_ENUM(TextFormat)
    enum WrapMode { NoWrap = 0, WordWrap = 1, WrapAnywhere = 3, WrapAtWordBoundaryOrAnywhere = 4, Wrap = 4 };
    Q_ENUM(WrapMode)
    enum SelectionMode { SelectCharacters, SelectWords };
    Q_ENUM(SelectionMode)

    explicit QQuickTextEdit(QQuickItem *parent = nullptr);
    ~QQuickTextEdit() override;

    QString text() const;
    void setText(const QString &text);
    TextFormat textFormat() const { return m_format; }
    void setTextFormat(TextFormat format);
    QFont font() const { return m_font; }
    void setFont(const QFont &font);
    QColor color() const { return m_color; }
    void setColor(const QColor &color);
    QColor selectionColor() const { return m_selectionColor; }
    void setSelectionColor(const QColor &color);
    QColor selectedTextColor() const { return m_selectedTextColor; }
    void setSelectedTextColor(const QColor &color);
    HAlignment hAlign() const { return m_hAlign; }
    void setHAlign(HAlignment align);
    VAlignment vAlign() const { return m_vAlign; }
    void setVAlign(VAlignment align);
    WrapMode wrapMode() const { return m_wrap; }
    void setWrapMode(WrapMode mode);
    int lineCount() const;
    int length() const;
    qreal contentWidth() const;
    qreal contentHeight() const;
    bool isReadOnly() const { return m_readOnly; }
    void setReadOnly(bool readOnly);
    bool isCursorVisible() const { return m_cursorVisible; }
    void setCursorVisible(bool visible);
    int cursorPosition() const { return m_cursor.position(); }
    void setCursorPosition(int position);
    QRectF cursorRectangle() const;
    int selectionStart() const { return m_cursor.selectionStart(); }
    int selectionEnd() const { return m_cursor.selectionEnd(); }
    QString selectedText() const;
    bool focusOnPress() const { return m_focusOnPress; }
    void setFocusOnPress(bool focusOnPress);
    bool persistentSelection() const { return m_persistentSelection; }
    void setPersistentSelection(bool persistent);
    qreal textMargin() const;
    void setTextMargin(qreal margin);
    bool selectByMouse() const { return m_selectByMouse; }
    void setSelectByMouse(bool select);
    bool selectByKeyboard() const { return m_selectByKeyboard; }
    void setSelectByKeyboard(bool select);
    SelectionMode mouseSelectionMode() const { return m_mouseSelectionMode; }
    void setMouseSelectionMode(SelectionMode mode);
    bool canPaste() const;
    bool canUndo() const;
    bool canRedo() const;
    bool isInputMethodComposing() const { return !m_preedit.isEmpty(); }
    QUrl baseUrl() const;
    void setBaseUrl(const QUrl &url);
    QQuickTextDocument *textDocument();
    QString hoveredLink() const { return m_hoveredLink; }
    qreal padding() const { return m_padding; }
    void setPadding(qreal padding);
    qreal leftPadding() const { return m_leftPadding < 0 ? m_padding : m_leftPadding; }
    void setLeftPadding(qreal padding);
    qreal rightPadding() const { return m_rightPadding < 0 ? m_padding : m_rightPadding; }
    void setRightPadding(qreal padding);
    qreal topPadding() const { return m_topPadding < 0 ? m_padding : m_topPadding; }
    void setTopPadding(qreal padding);
    qreal bottomPadding() const { return m_bottomPadding < 0 ? m_padding : m_bottomPadding; }
    void setBottomPadding(qreal padding);
    qreal tabStopDistance() const;
    void setTabStopDistance(qreal distance);
    bool overwriteMode() const { return m_overwrite; }
    void setOverwriteMode(bool overwrite);
    QString preeditText() const { return m_preedit; }

    // The document and the cursor of the editor, for QQuickTextDocument and the tests.
    QTextDocument *document() const { return m_document; }
    QTextCursor textCursor() const { return m_cursor; }
    // Makes `document` the document of the editor, or a new one of its own for null.
    void setDocument(QTextDocument *document);
    // Shows `text`, read as `format`, as the contents of a file: the text format stays.
    void loadContents(const QString &text, TextFormat format);

    QVariant inputMethodQuery(Qt::InputMethodQuery query) const override;

    Q_INVOKABLE void selectAll();
    Q_INVOKABLE void selectWord();
    Q_INVOKABLE void select(int start, int end);
    Q_INVOKABLE void deselect();
    Q_INVOKABLE bool isRightToLeft(int start, int end) const;
    Q_INVOKABLE int positionAt(qreal x, qreal y) const;
    Q_INVOKABLE QRectF positionToRectangle(int position) const;
    Q_INVOKABLE void moveCursorSelection(int position, SelectionMode mode = SelectCharacters);
    Q_INVOKABLE void cut();
    Q_INVOKABLE void copy();
    Q_INVOKABLE void paste();
    Q_INVOKABLE void undo();
    Q_INVOKABLE void redo();
    Q_INVOKABLE void insert(int position, const QString &text);
    Q_INVOKABLE void remove(int start, int end);
    Q_INVOKABLE QString getText(int start, int end) const;
    Q_INVOKABLE QString getFormattedText(int start, int end) const;
    Q_INVOKABLE void append(const QString &text);
    Q_INVOKABLE void clear();
    Q_INVOKABLE QString linkAt(qreal x, qreal y) const;

signals:
    void textChanged() { emitSignal(&QQuickTextEdit::textChanged); }
    void textFormatChanged(QQuickTextEdit::TextFormat textFormat) {
        emitSignal(&QQuickTextEdit::textFormatChanged, textFormat);
    }
    void fontChanged(const QFont &font) { emitSignal(&QQuickTextEdit::fontChanged, font); }
    void colorChanged(const QColor &color) { emitSignal(&QQuickTextEdit::colorChanged, color); }
    void selectionColorChanged(const QColor &color) { emitSignal(&QQuickTextEdit::selectionColorChanged, color); }
    void selectedTextColorChanged(const QColor &color) { emitSignal(&QQuickTextEdit::selectedTextColorChanged, color); }
    void horizontalAlignmentChanged(QQuickTextEdit::HAlignment alignment) {
        emitSignal(&QQuickTextEdit::horizontalAlignmentChanged, alignment);
    }
    void verticalAlignmentChanged(QQuickTextEdit::VAlignment alignment) {
        emitSignal(&QQuickTextEdit::verticalAlignmentChanged, alignment);
    }
    void wrapModeChanged() { emitSignal(&QQuickTextEdit::wrapModeChanged); }
    void lineCountChanged() { emitSignal(&QQuickTextEdit::lineCountChanged); }
    void contentSizeChanged() { emitSignal(&QQuickTextEdit::contentSizeChanged); }
    void readOnlyChanged(bool isReadOnly) { emitSignal(&QQuickTextEdit::readOnlyChanged, isReadOnly); }
    void cursorVisibleChanged(bool isCursorVisible) {
        emitSignal(&QQuickTextEdit::cursorVisibleChanged, isCursorVisible);
    }
    void cursorPositionChanged() { emitSignal(&QQuickTextEdit::cursorPositionChanged); }
    void cursorRectangleChanged() { emitSignal(&QQuickTextEdit::cursorRectangleChanged); }
    void selectionStartChanged() { emitSignal(&QQuickTextEdit::selectionStartChanged); }
    void selectionEndChanged() { emitSignal(&QQuickTextEdit::selectionEndChanged); }
    void selectedTextChanged() { emitSignal(&QQuickTextEdit::selectedTextChanged); }
    void activeFocusOnPressChanged(bool activeFocusOnPressed) {
        emitSignal(&QQuickTextEdit::activeFocusOnPressChanged, activeFocusOnPressed);
    }
    void persistentSelectionChanged(bool isPersistentSelection) {
        emitSignal(&QQuickTextEdit::persistentSelectionChanged, isPersistentSelection);
    }
    void textMarginChanged(qreal textMargin) { emitSignal(&QQuickTextEdit::textMarginChanged, textMargin); }
    void selectByMouseChanged(bool selectByMouse) { emitSignal(&QQuickTextEdit::selectByMouseChanged, selectByMouse); }
    void selectByKeyboardChanged(bool selectByKeyboard) {
        emitSignal(&QQuickTextEdit::selectByKeyboardChanged, selectByKeyboard);
    }
    void mouseSelectionModeChanged(QQuickTextEdit::SelectionMode mode) {
        emitSignal(&QQuickTextEdit::mouseSelectionModeChanged, mode);
    }
    void canPasteChanged() { emitSignal(&QQuickTextEdit::canPasteChanged); }
    void canUndoChanged() { emitSignal(&QQuickTextEdit::canUndoChanged); }
    void canRedoChanged() { emitSignal(&QQuickTextEdit::canRedoChanged); }
    void inputMethodComposingChanged() { emitSignal(&QQuickTextEdit::inputMethodComposingChanged); }
    void baseUrlChanged() { emitSignal(&QQuickTextEdit::baseUrlChanged); }
    void linkActivated(const QString &link) { emitSignal(&QQuickTextEdit::linkActivated, link); }
    void linkHovered(const QString &link) { emitSignal(&QQuickTextEdit::linkHovered, link); }
    void paddingChanged() { emitSignal(&QQuickTextEdit::paddingChanged); }
    void leftPaddingChanged() { emitSignal(&QQuickTextEdit::leftPaddingChanged); }
    void rightPaddingChanged() { emitSignal(&QQuickTextEdit::rightPaddingChanged); }
    void topPaddingChanged() { emitSignal(&QQuickTextEdit::topPaddingChanged); }
    void bottomPaddingChanged() { emitSignal(&QQuickTextEdit::bottomPaddingChanged); }
    void tabStopDistanceChanged(qreal distance) { emitSignal(&QQuickTextEdit::tabStopDistanceChanged, distance); }
    void overwriteModeChanged(bool overwriteMode) { emitSignal(&QQuickTextEdit::overwriteModeChanged, overwriteMode); }
    void preeditTextChanged() { emitSignal(&QQuickTextEdit::preeditTextChanged); }
    void editingFinished() { emitSignal(&QQuickTextEdit::editingFinished); }
    void textEdited() { emitSignal(&QQuickTextEdit::textEdited); }

protected:
    QSGNode *updatePaintNode(QSGNode *oldNode, UpdatePaintNodeData *data) override;
    void keyPressEvent(QKeyEvent *event) override;
    void inputMethodEvent(QInputMethodEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;
    void hoverMoveEvent(QHoverEvent *event) override;
    void hoverLeaveEvent(QHoverEvent *event) override;
    void focusInEvent(QFocusEvent *event) override;
    void focusOutEvent(QFocusEvent *event) override;
    void geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) override;

private:
    // The text format that the text is read in: AutoText is RichText for text that looks like HTML.
    bool isRich(const QString &text) const;
    void documentChanged();
    // Emits the signals of the cursor and the selection that changed.
    void syncCursor();
    void moveCursor(int position, bool select);
    void move(QTextCursor::MoveOperation operation, bool select);
    void insertText(const QString &text, bool edited);
    void updateLayout();
    void updateDocumentWidth();
    QPointF textOffset() const;
    // The position on the line above or below `position`, at the same x.
    int verticalMove(int position, int lines) const;
    // The start or end of the line, as laid out, that `position` is on.
    int lineEdge(int position, bool end) const;
    void setHoveredLink(const QString &link);

    QTextDocument *m_document = nullptr; // a child of the editor, or one given to it
    QString m_source;                    // the text that setText() set, read again if the text format changes
    bool m_edited = false;               // the text was edited since setText()
    int m_lastPosition = 0;
    int m_lastStart = 0;
    int m_lastEnd = 0;
    QString m_lastSelected;
    QRectF m_lastCursorRect;
    QList<QMetaObject::Connection> m_connections;
    QTextCursor m_cursor;
    QQuickTextDocument *m_textDocument = nullptr;
    TextFormat m_format = PlainText;
    bool m_rich = false; // the text is read as rich text
    QFont m_font;
    QColor m_color = Qt::black;
    QColor m_selectionColor = QColor(0, 0, 128);
    QColor m_selectedTextColor = Qt::white;
    HAlignment m_hAlign = AlignLeft;
    VAlignment m_vAlign = AlignTop;
    WrapMode m_wrap = NoWrap;
    bool m_readOnly = false;
    bool m_cursorVisible = false;
    bool m_focusOnPress = true;
    bool m_persistentSelection = false;
    bool m_selectByMouse = true;
    bool m_selectByKeyboard = true;
    SelectionMode m_mouseSelectionMode = SelectCharacters;
    bool m_overwrite = false;
    qreal m_padding = 0;
    qreal m_leftPadding = -1;
    qreal m_rightPadding = -1;
    qreal m_topPadding = -1;
    qreal m_bottomPadding = -1;
    QString m_preedit;
    QString m_hoveredLink;
    QString m_pressedLink;
    int m_lineCount = 1;
    bool m_selecting = false; // the mouse is selecting
    bool m_canUndo = false;
    bool m_canRedo = false;
    bool m_settingText = false; // setText() is changing the document
    QSizeF m_contentSize;
};
