// MIT License - see LICENSE
#pragma once

#include <QtCore/qpointer.h>
#include <QtGui/qcolor.h>
#include <QtGui/qfont.h>
#include <QtGui/qvalidator.h>
#include <QtQuick/qquickitem.h>

#include <limits>

// Text: a text drawn in one font, in lines that it wraps and elides.
class QQuickText : public QQuickItem {
    Q_OBJECT
    Q_PROPERTY(QString text READ text WRITE setText NOTIFY textChanged)
    Q_PROPERTY(QFont font READ font WRITE setFont NOTIFY fontChanged)
    Q_PROPERTY(QColor color READ color WRITE setColor NOTIFY colorChanged)
    Q_PROPERTY(QColor styleColor READ styleColor WRITE setStyleColor NOTIFY styleColorChanged)
    Q_PROPERTY(TextStyle style READ style WRITE setStyle NOTIFY styleChanged)
    Q_PROPERTY(HAlignment horizontalAlignment READ hAlign WRITE setHAlign NOTIFY horizontalAlignmentChanged)
    Q_PROPERTY(VAlignment verticalAlignment READ vAlign WRITE setVAlign NOTIFY verticalAlignmentChanged)
    Q_PROPERTY(WrapMode wrapMode READ wrapMode WRITE setWrapMode NOTIFY wrapModeChanged)
    Q_PROPERTY(TextElideMode elide READ elideMode WRITE setElideMode NOTIFY elideModeChanged)
    Q_PROPERTY(TextFormat textFormat READ textFormat WRITE setTextFormat NOTIFY textFormatChanged)
    Q_PROPERTY(int maximumLineCount READ maximumLineCount WRITE setMaximumLineCount RESET resetMaximumLineCount NOTIFY
                   maximumLineCountChanged)
    Q_PROPERTY(int lineCount READ lineCount NOTIFY lineCountChanged)
    Q_PROPERTY(bool truncated READ truncated NOTIFY truncatedChanged)
    Q_PROPERTY(qreal contentWidth READ contentWidth NOTIFY contentWidthChanged)
    Q_PROPERTY(qreal contentHeight READ contentHeight NOTIFY contentHeightChanged)
    Q_PROPERTY(qreal lineHeight READ lineHeight WRITE setLineHeight NOTIFY lineHeightChanged)
    Q_PROPERTY(qreal padding READ padding WRITE setPadding NOTIFY paddingChanged)
    Q_PROPERTY(qreal leftPadding READ leftPadding WRITE setLeftPadding NOTIFY leftPaddingChanged)
    Q_PROPERTY(qreal rightPadding READ rightPadding WRITE setRightPadding NOTIFY rightPaddingChanged)
    Q_PROPERTY(qreal topPadding READ topPadding WRITE setTopPadding NOTIFY topPaddingChanged)
    Q_PROPERTY(qreal bottomPadding READ bottomPadding WRITE setBottomPadding NOTIFY bottomPaddingChanged)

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
    enum TextStyle { Normal, Outline, Raised, Sunken };
    Q_ENUM(TextStyle)
    enum TextFormat { PlainText = 0, RichText = 1, AutoText = 2, StyledText = 4, MarkdownText = 3 };
    Q_ENUM(TextFormat)
    enum TextElideMode {
        ElideLeft = Qt::ElideLeft,
        ElideRight = Qt::ElideRight,
        ElideMiddle = Qt::ElideMiddle,
        ElideNone = Qt::ElideNone
    };
    Q_ENUM(TextElideMode)
    enum WrapMode { NoWrap = 0, WordWrap = 1, WrapAnywhere = 3, WrapAtWordBoundaryOrAnywhere = 4, Wrap = 4 };
    Q_ENUM(WrapMode)

    explicit QQuickText(QQuickItem *parent = nullptr);
    ~QQuickText() override;

    QString text() const { return m_text; }
    void setText(const QString &text);
    QFont font() const { return m_font; }
    void setFont(const QFont &font);
    QColor color() const { return m_color; }
    void setColor(const QColor &color);
    QColor styleColor() const { return m_styleColor; }
    void setStyleColor(const QColor &color);
    TextStyle style() const { return m_style; }
    void setStyle(TextStyle style);
    HAlignment hAlign() const { return m_hAlign; }
    void setHAlign(HAlignment align);
    VAlignment vAlign() const { return m_vAlign; }
    void setVAlign(VAlignment align);
    WrapMode wrapMode() const { return m_wrapMode; }
    void setWrapMode(WrapMode mode);
    TextElideMode elideMode() const { return m_elide; }
    void setElideMode(TextElideMode mode);
    TextFormat textFormat() const { return m_format; }
    void setTextFormat(TextFormat format);
    int maximumLineCount() const { return m_maximumLineCount; }
    void setMaximumLineCount(int lines);
    void resetMaximumLineCount() { setMaximumLineCount(std::numeric_limits<int>::max()); }
    int lineCount() const { return static_cast<int>(m_lines.size()); }
    bool truncated() const { return m_truncated; }
    qreal contentWidth() const { return m_contentSize.width(); }
    qreal contentHeight() const { return m_contentSize.height(); }
    qreal lineHeight() const { return m_lineHeight; }
    void setLineHeight(qreal lineHeight);
    qreal padding() const { return m_padding; }
    void setPadding(qreal padding);
    qreal leftPadding() const { return m_paddings[0] < 0 ? m_padding : m_paddings[0]; }
    void setLeftPadding(qreal p) { setOnePadding(0, p); }
    qreal rightPadding() const { return m_paddings[1] < 0 ? m_padding : m_paddings[1]; }
    void setRightPadding(qreal p) { setOnePadding(1, p); }
    qreal topPadding() const { return m_paddings[2] < 0 ? m_padding : m_paddings[2]; }
    void setTopPadding(qreal p) { setOnePadding(2, p); }
    qreal bottomPadding() const { return m_paddings[3] < 0 ? m_padding : m_paddings[3]; }
    void setBottomPadding(qreal p) { setOnePadding(3, p); }

    // Breaks `text` into the lines that fit `width` (no limit when negative), as Text wraps them.
    static QStringList layoutLines(const QString &text, const QFont &font, qreal width, WrapMode wrap);

signals:
    void textChanged(const QString &text) { emitSignal(&QQuickText::textChanged, text); }
    void fontChanged(const QFont &font) { emitSignal(&QQuickText::fontChanged, font); }
    void colorChanged() { emitSignal(&QQuickText::colorChanged); }
    void styleColorChanged() { emitSignal(&QQuickText::styleColorChanged); }
    void styleChanged(QQuickText::TextStyle style) { emitSignal(&QQuickText::styleChanged, style); }
    void horizontalAlignmentChanged(QQuickText::HAlignment alignment) {
        emitSignal(&QQuickText::horizontalAlignmentChanged, alignment);
    }
    void verticalAlignmentChanged(QQuickText::VAlignment alignment) {
        emitSignal(&QQuickText::verticalAlignmentChanged, alignment);
    }
    void wrapModeChanged() { emitSignal(&QQuickText::wrapModeChanged); }
    void elideModeChanged(QQuickText::TextElideMode mode) { emitSignal(&QQuickText::elideModeChanged, mode); }
    void textFormatChanged(QQuickText::TextFormat format) { emitSignal(&QQuickText::textFormatChanged, format); }
    void maximumLineCountChanged() { emitSignal(&QQuickText::maximumLineCountChanged); }
    void lineCountChanged() { emitSignal(&QQuickText::lineCountChanged); }
    void truncatedChanged() { emitSignal(&QQuickText::truncatedChanged); }
    void contentWidthChanged(qreal contentWidth) { emitSignal(&QQuickText::contentWidthChanged, contentWidth); }
    void contentHeightChanged(qreal contentHeight) { emitSignal(&QQuickText::contentHeightChanged, contentHeight); }
    void lineHeightChanged(qreal lineHeight) { emitSignal(&QQuickText::lineHeightChanged, lineHeight); }
    void paddingChanged() { emitSignal(&QQuickText::paddingChanged); }
    void leftPaddingChanged() { emitSignal(&QQuickText::leftPaddingChanged); }
    void rightPaddingChanged() { emitSignal(&QQuickText::rightPaddingChanged); }
    void topPaddingChanged() { emitSignal(&QQuickText::topPaddingChanged); }
    void bottomPaddingChanged() { emitSignal(&QQuickText::bottomPaddingChanged); }

protected:
    QSGNode *updatePaintNode(QSGNode *oldNode, UpdatePaintNodeData *data) override;
    void geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) override;
    void componentComplete() override;

private:
    void setOnePadding(int side, qreal padding);
    void relayout();

    QString m_text;
    QFont m_font;
    QColor m_color = Qt::black;
    QColor m_styleColor = Qt::black;
    TextStyle m_style = Normal;
    HAlignment m_hAlign = AlignLeft;
    VAlignment m_vAlign = AlignTop;
    WrapMode m_wrapMode = NoWrap;
    TextElideMode m_elide = ElideNone;
    TextFormat m_format = AutoText;
    int m_maximumLineCount = std::numeric_limits<int>::max();
    qreal m_lineHeight = 1;
    qreal m_padding = 0;
    qreal m_paddings[4] = {-1, -1, -1, -1};
    QStringList m_lines;
    QSizeF m_contentSize;
    bool m_truncated = false;
    bool m_layingOut = false;
    int m_relayouts = 0;
};

// TextInput: one line of text to edit.
class QQuickTextInput : public QQuickItem {
    Q_OBJECT
    Q_PROPERTY(QString text READ text WRITE setText NOTIFY textChanged)
    Q_PROPERTY(QString displayText READ displayText NOTIFY displayTextChanged)
    Q_PROPERTY(QFont font READ font WRITE setFont NOTIFY fontChanged)
    Q_PROPERTY(QColor color READ color WRITE setColor NOTIFY colorChanged)
    Q_PROPERTY(QColor selectionColor READ selectionColor WRITE setSelectionColor NOTIFY selectionColorChanged)
    Q_PROPERTY(
        QColor selectedTextColor READ selectedTextColor WRITE setSelectedTextColor NOTIFY selectedTextColorChanged)
    Q_PROPERTY(QQuickText::HAlignment horizontalAlignment READ hAlign WRITE setHAlign NOTIFY horizontalAlignmentChanged)
    Q_PROPERTY(QQuickText::VAlignment verticalAlignment READ vAlign WRITE setVAlign NOTIFY verticalAlignmentChanged)
    Q_PROPERTY(bool readOnly READ isReadOnly WRITE setReadOnly NOTIFY readOnlyChanged)
    Q_PROPERTY(int maximumLength READ maxLength WRITE setMaxLength NOTIFY maximumLengthChanged)
    Q_PROPERTY(EchoMode echoMode READ echoMode WRITE setEchoMode NOTIFY echoModeChanged)
    Q_PROPERTY(
        QString passwordCharacter READ passwordCharacter WRITE setPasswordCharacter NOTIFY passwordCharacterChanged)
    Q_PROPERTY(int cursorPosition READ cursorPosition WRITE setCursorPosition NOTIFY cursorPositionChanged)
    Q_PROPERTY(bool cursorVisible READ isCursorVisible WRITE setCursorVisible NOTIFY cursorVisibleChanged)
    Q_PROPERTY(QRectF cursorRectangle READ cursorRectangle NOTIFY cursorRectangleChanged)
    Q_PROPERTY(int selectionStart READ selectionStart NOTIFY selectionStartChanged)
    Q_PROPERTY(int selectionEnd READ selectionEnd NOTIFY selectionEndChanged)
    Q_PROPERTY(QString selectedText READ selectedText NOTIFY selectedTextChanged)
    Q_PROPERTY(QValidator *validator READ validator WRITE setValidator NOTIFY validatorChanged)
    Q_PROPERTY(bool acceptableInput READ hasAcceptableInput NOTIFY acceptableInputChanged)
    Q_PROPERTY(bool activeFocusOnPress READ focusOnPress WRITE setFocusOnPress NOTIFY activeFocusOnPressChanged)
    Q_PROPERTY(bool autoScroll READ autoScroll WRITE setAutoScroll NOTIFY autoScrollChanged)
    Q_PROPERTY(bool selectByMouse READ selectByMouse WRITE setSelectByMouse NOTIFY selectByMouseChanged)
    Q_PROPERTY(qreal contentWidth READ contentWidth NOTIFY contentSizeChanged)
    Q_PROPERTY(qreal contentHeight READ contentHeight NOTIFY contentSizeChanged)
    Q_PROPERTY(qreal padding READ padding WRITE setPadding NOTIFY paddingChanged)
    Q_PROPERTY(QString preeditText READ preeditText NOTIFY preeditTextChanged)

public:
    enum EchoMode { Normal, NoEcho, Password, PasswordEchoOnEdit };
    Q_ENUM(EchoMode)

    explicit QQuickTextInput(QQuickItem *parent = nullptr);
    ~QQuickTextInput() override;

    QString text() const { return m_text; }
    void setText(const QString &text);
    QString displayText() const;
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
    bool isReadOnly() const { return m_readOnly; }
    void setReadOnly(bool readOnly);
    int maxLength() const { return m_maxLength; }
    void setMaxLength(int length);
    EchoMode echoMode() const { return m_echoMode; }
    void setEchoMode(EchoMode mode);
    QString passwordCharacter() const { return m_passwordCharacter; }
    void setPasswordCharacter(const QString &character);
    int cursorPosition() const { return m_cursor; }
    void setCursorPosition(int position);
    bool isCursorVisible() const { return m_cursorVisible; }
    void setCursorVisible(bool visible);
    QRectF cursorRectangle() const;
    int selectionStart() const { return std::min(m_cursor, m_anchor); }
    int selectionEnd() const { return std::max(m_cursor, m_anchor); }
    QString selectedText() const;
    QValidator *validator() const { return m_validator; }
    void setValidator(QValidator *validator);
    bool hasAcceptableInput() const;
    bool focusOnPress() const { return m_focusOnPress; }
    void setFocusOnPress(bool focusOnPress);
    bool autoScroll() const { return m_autoScroll; }
    void setAutoScroll(bool autoScroll);
    bool selectByMouse() const { return m_selectByMouse; }
    void setSelectByMouse(bool select);
    qreal contentWidth() const;
    qreal contentHeight() const;
    qreal padding() const { return m_padding; }
    void setPadding(qreal padding);
    QString preeditText() const { return m_preedit; }

    QVariant inputMethodQuery(Qt::InputMethodQuery query) const override;

    Q_INVOKABLE void selectAll();
    Q_INVOKABLE void select(int start, int end);
    Q_INVOKABLE void deselect();
    Q_INVOKABLE void insert(int position, const QString &text);
    Q_INVOKABLE void remove(int start, int end);
    Q_INVOKABLE void clear();
    Q_INVOKABLE void copy();
    Q_INVOKABLE void cut();
    Q_INVOKABLE void paste();
    Q_INVOKABLE int positionAt(qreal x, qreal y = 0) const;
    Q_INVOKABLE QRectF positionToRectangle(int position) const;

signals:
    void textChanged() { emitSignal(&QQuickTextInput::textChanged); }
    void displayTextChanged() { emitSignal(&QQuickTextInput::displayTextChanged); }
    void fontChanged(const QFont &font) { emitSignal(&QQuickTextInput::fontChanged, font); }
    void colorChanged() { emitSignal(&QQuickTextInput::colorChanged); }
    void selectionColorChanged() { emitSignal(&QQuickTextInput::selectionColorChanged); }
    void selectedTextColorChanged() { emitSignal(&QQuickTextInput::selectedTextColorChanged); }
    void horizontalAlignmentChanged(QQuickText::HAlignment alignment) {
        emitSignal(&QQuickTextInput::horizontalAlignmentChanged, alignment);
    }
    void verticalAlignmentChanged(QQuickText::VAlignment alignment) {
        emitSignal(&QQuickTextInput::verticalAlignmentChanged, alignment);
    }
    void readOnlyChanged(bool readOnly) { emitSignal(&QQuickTextInput::readOnlyChanged, readOnly); }
    void maximumLengthChanged(int maximumLength) { emitSignal(&QQuickTextInput::maximumLengthChanged, maximumLength); }
    void echoModeChanged(QQuickTextInput::EchoMode echoMode) {
        emitSignal(&QQuickTextInput::echoModeChanged, echoMode);
    }
    void passwordCharacterChanged() { emitSignal(&QQuickTextInput::passwordCharacterChanged); }
    void cursorPositionChanged() { emitSignal(&QQuickTextInput::cursorPositionChanged); }
    void cursorVisibleChanged(bool cursorVisible) { emitSignal(&QQuickTextInput::cursorVisibleChanged, cursorVisible); }
    void cursorRectangleChanged() { emitSignal(&QQuickTextInput::cursorRectangleChanged); }
    void selectionStartChanged() { emitSignal(&QQuickTextInput::selectionStartChanged); }
    void selectionEndChanged() { emitSignal(&QQuickTextInput::selectionEndChanged); }
    void selectedTextChanged() { emitSignal(&QQuickTextInput::selectedTextChanged); }
    void validatorChanged() { emitSignal(&QQuickTextInput::validatorChanged); }
    void acceptableInputChanged() { emitSignal(&QQuickTextInput::acceptableInputChanged); }
    void activeFocusOnPressChanged(bool activeFocusOnPress) {
        emitSignal(&QQuickTextInput::activeFocusOnPressChanged, activeFocusOnPress);
    }
    void autoScrollChanged(bool autoScroll) { emitSignal(&QQuickTextInput::autoScrollChanged, autoScroll); }
    void selectByMouseChanged(bool selectByMouse) { emitSignal(&QQuickTextInput::selectByMouseChanged, selectByMouse); }
    void contentSizeChanged() { emitSignal(&QQuickTextInput::contentSizeChanged); }
    void paddingChanged() { emitSignal(&QQuickTextInput::paddingChanged); }
    void preeditTextChanged() { emitSignal(&QQuickTextInput::preeditTextChanged); }
    void accepted() { emitSignal(&QQuickTextInput::accepted); }
    void editingFinished() { emitSignal(&QQuickTextInput::editingFinished); }
    void textEdited() { emitSignal(&QQuickTextInput::textEdited); }

protected:
    QSGNode *updatePaintNode(QSGNode *oldNode, UpdatePaintNodeData *data) override;
    void keyPressEvent(QKeyEvent *event) override;
    void inputMethodEvent(QInputMethodEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;
    void focusInEvent(QFocusEvent *event) override;
    void focusOutEvent(QFocusEvent *event) override;
    void geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) override;

private:
    void moveCursor(int position, bool select);
    void replaceSelection(const QString &text, bool edited);
    void setTextInternal(const QString &text, bool edited);
    void updateImplicitSize();
    void updateScroll();
    qreal textX() const;
    qreal textY() const;
    qreal xOf(int position) const;

    QString m_text;
    QString m_preedit;
    QFont m_font;
    QColor m_color = Qt::black;
    QColor m_selectionColor = QColor(0, 0, 128);
    QColor m_selectedTextColor = Qt::white;
    QQuickText::HAlignment m_hAlign = QQuickText::AlignLeft;
    QQuickText::VAlignment m_vAlign = QQuickText::AlignTop;
    bool m_readOnly = false;
    int m_maxLength = 32767;
    EchoMode m_echoMode = Normal;
    QString m_passwordCharacter = QStringLiteral("\u2022");
    int m_cursor = 0;
    int m_anchor = 0;
    bool m_cursorVisible = false;
    QPointer<QValidator> m_validator;
    bool m_focusOnPress = true;
    bool m_autoScroll = true;
    bool m_selectByMouse = true;
    qreal m_padding = 0;
    qreal m_scroll = 0;
    bool m_acceptable = true;
};
