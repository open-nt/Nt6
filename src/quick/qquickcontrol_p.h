// MIT License - see LICENSE
#pragma once

#include "qquickitem_p.h"
#include "qquicktext_p.h"

#include <QtCore/qpointer.h>
#include <QtCore/qtimer.h>
#include <QtCore/qvariant.h>
#include <QtGui/qcolor.h>
#include <QtGui/qfont.h>
#include <QtGui/qpainter.h>
#include <QtQml/qqmllist.h>
#include <QtQuick/qquickpainteditem.h>

#include <functional>

class QQuickAbstractButton;
class QQuickButtonGroup;
class QQuickAction;

// Gives an item that is not this control an implicit size: setImplicitSize() is protected.
inline void setItemImplicitSize(QQuickItem *item, qreal width, qreal height) {
    item->setImplicitWidth(width);
    item->setImplicitHeight(height);
}

// The colours the built-in look of Nt Quick Controls draws with.
namespace QQuickControlColors {
QColor window();
QColor windowText();
QColor button();
QColor buttonHovered();
QColor buttonDown();
QColor buttonChecked();
QColor buttonText();
QColor base();
QColor border();
QColor mid();
QColor accent();
QColor accentText();
QColor disabledText();
QColor placeholderText();
} // namespace QQuickControlColors

// The built-in indicators, shared by the buttons and the item delegates.
namespace QQuickControlPaint {
QColor dimmed(QColor color, bool enabled);
void checkIndicator(QPainter *painter, const QSizeF &size, Qt::CheckState state, bool down, bool focus, bool enabled);
void radioIndicator(QPainter *painter, const QSizeF &size, bool checked, bool down, bool focus, bool enabled);
void switchIndicator(QPainter *painter, const QSizeF &size, qreal position, bool down, bool focus, bool enabled);
} // namespace QQuickControlPaint

// An item that draws one part of a control's built-in look with a callback.
class QQuickControlVisual : public QQuickPaintedItem {
public:
    using Painter = std::function<void(QPainter *, const QSizeF &)>;
    QQuickControlVisual(QQuickItem *control, Painter painter, qreal implicitW, qreal implicitH);
    void paint(QPainter *painter) override;

private:
    Painter m_painter;
};

// The base of the controls: background, content item, padding and font.
class QQuickControl : public QQuickItem, public QQuickItemChangeListener {
    Q_OBJECT
    Q_PROPERTY(QFont font READ font WRITE setFont RESET resetFont NOTIFY fontChanged)
    Q_PROPERTY(qreal availableWidth READ availableWidth NOTIFY availableWidthChanged)
    Q_PROPERTY(qreal availableHeight READ availableHeight NOTIFY availableHeightChanged)
    Q_PROPERTY(qreal padding READ padding WRITE setPadding RESET resetPadding NOTIFY paddingChanged)
    Q_PROPERTY(qreal topPadding READ topPadding WRITE setTopPadding RESET resetTopPadding NOTIFY topPaddingChanged)
    Q_PROPERTY(qreal leftPadding READ leftPadding WRITE setLeftPadding RESET resetLeftPadding NOTIFY leftPaddingChanged)
    Q_PROPERTY(
        qreal rightPadding READ rightPadding WRITE setRightPadding RESET resetRightPadding NOTIFY rightPaddingChanged)
    Q_PROPERTY(qreal bottomPadding READ bottomPadding WRITE setBottomPadding RESET resetBottomPadding NOTIFY
                   bottomPaddingChanged)
    Q_PROPERTY(qreal spacing READ spacing WRITE setSpacing RESET resetSpacing NOTIFY spacingChanged)
    Q_PROPERTY(bool hovered READ isHovered NOTIFY hoveredChanged)
    Q_PROPERTY(bool hoverEnabled READ hoverEnabled WRITE setHoverEnabled NOTIFY hoverEnabledChanged)
    Q_PROPERTY(bool visualFocus READ hasVisualFocus NOTIFY visualFocusChanged)
    Q_PROPERTY(Qt::FocusPolicy focusPolicy READ focusPolicy WRITE setFocusPolicy NOTIFY focusPolicyChanged)
    Q_PROPERTY(QQuickItem *background READ background WRITE setBackground NOTIFY backgroundChanged)
    Q_PROPERTY(QQuickItem *contentItem READ contentItem WRITE setContentItem NOTIFY contentItemChanged)
    Q_PROPERTY(qreal implicitContentWidth READ implicitContentWidth NOTIFY implicitContentWidthChanged)
    Q_PROPERTY(qreal implicitContentHeight READ implicitContentHeight NOTIFY implicitContentHeightChanged)
    Q_PROPERTY(qreal implicitBackgroundWidth READ implicitBackgroundWidth NOTIFY implicitBackgroundWidthChanged)
    Q_PROPERTY(qreal implicitBackgroundHeight READ implicitBackgroundHeight NOTIFY implicitBackgroundHeightChanged)

public:
    explicit QQuickControl(QQuickItem *parent = nullptr);
    ~QQuickControl() override;

    QFont font() const { return m_font; }
    void setFont(const QFont &font);
    void resetFont();

    qreal availableWidth() const;
    qreal availableHeight() const;

    qreal padding() const { return m_padding; }
    void setPadding(qreal padding);
    void resetPadding();
    qreal topPadding() const;
    void setTopPadding(qreal padding);
    void resetTopPadding();
    qreal leftPadding() const;
    void setLeftPadding(qreal padding);
    void resetLeftPadding();
    qreal rightPadding() const;
    void setRightPadding(qreal padding);
    void resetRightPadding();
    qreal bottomPadding() const;
    void setBottomPadding(qreal padding);
    void resetBottomPadding();

    qreal spacing() const { return m_spacing; }
    void setSpacing(qreal spacing);
    void resetSpacing();

    bool isHovered() const { return m_hovered; }
    bool hoverEnabled() const { return m_hoverEnabled; }
    void setHoverEnabled(bool enabled);
    bool hasVisualFocus() const { return m_visualFocus; }
    Qt::FocusPolicy focusPolicy() const { return m_focusPolicy; }
    void setFocusPolicy(Qt::FocusPolicy policy);

    QQuickItem *background() const { return m_background; }
    void setBackground(QQuickItem *background);
    QQuickItem *contentItem() const { return m_contentItem; }
    void setContentItem(QQuickItem *item);

    qreal implicitContentWidth() const;
    qreal implicitContentHeight() const;
    qreal implicitBackgroundWidth() const;
    qreal implicitBackgroundHeight() const;

    // Redraws the built-in parts of the look after a state change.
    void updateVisuals();

signals:
    void fontChanged() { emitSignal(&QQuickControl::fontChanged); }
    void availableWidthChanged() { emitSignal(&QQuickControl::availableWidthChanged); }
    void availableHeightChanged() { emitSignal(&QQuickControl::availableHeightChanged); }
    void paddingChanged() { emitSignal(&QQuickControl::paddingChanged); }
    void topPaddingChanged() { emitSignal(&QQuickControl::topPaddingChanged); }
    void leftPaddingChanged() { emitSignal(&QQuickControl::leftPaddingChanged); }
    void rightPaddingChanged() { emitSignal(&QQuickControl::rightPaddingChanged); }
    void bottomPaddingChanged() { emitSignal(&QQuickControl::bottomPaddingChanged); }
    void spacingChanged() { emitSignal(&QQuickControl::spacingChanged); }
    void hoveredChanged() { emitSignal(&QQuickControl::hoveredChanged); }
    void hoverEnabledChanged() { emitSignal(&QQuickControl::hoverEnabledChanged); }
    void visualFocusChanged() { emitSignal(&QQuickControl::visualFocusChanged); }
    void focusPolicyChanged() { emitSignal(&QQuickControl::focusPolicyChanged); }
    void backgroundChanged() { emitSignal(&QQuickControl::backgroundChanged); }
    void contentItemChanged() { emitSignal(&QQuickControl::contentItemChanged); }
    void implicitContentWidthChanged() { emitSignal(&QQuickControl::implicitContentWidthChanged); }
    void implicitContentHeightChanged() { emitSignal(&QQuickControl::implicitContentHeightChanged); }
    void implicitBackgroundWidthChanged() { emitSignal(&QQuickControl::implicitBackgroundWidthChanged); }
    void implicitBackgroundHeightChanged() { emitSignal(&QQuickControl::implicitBackgroundHeightChanged); }

protected:
    // Makes \a background and \a content the built-in look, owned by the control until replaced.
    void setDefaultBackground(QQuickItem *background);
    void setDefaultContentItem(QQuickItem *content);
    QQuickControlVisual *makeVisual(QQuickControlVisual::Painter painter, qreal implicitW = 0, qreal implicitH = 0);
    // A text item that follows the control's font, for built-in content.
    QQuickText *makeLabel(const QString &text);

    // The rectangle the content item takes, inside the padding.
    virtual QRectF contentRect() const;
    // The size the control asks for from its parts.
    virtual QSizeF implicitControlSize() const;
    void layoutParts();
    void updateImplicitSize();
    virtual void fontChange();
    // Called when the content item is replaced, before the old one is deleted.
    virtual void contentItemChange(QQuickItem *newItem, QQuickItem *oldItem);
    // The colour of the built-in text label.
    virtual QColor defaultLabelColor() const;
    void itemChange(ItemChange change, const ItemChangeData &value) override;

    void geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) override;
    void componentComplete() override;
    void hoverEnterEvent(QHoverEvent *event) override;
    void hoverLeaveEvent(QHoverEvent *event) override;
    void focusInEvent(QFocusEvent *event) override;
    void focusOutEvent(QFocusEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;

    void itemImplicitWidthChanged(QQuickItem *item) override;
    void itemImplicitHeightChanged(QQuickItem *item) override;
    void itemDestroyed(QQuickItem *item) override;

    void setHovered(bool hovered);
    void setVisualFocus(bool visualFocus);
    void paddingChange();

    QList<QPointer<QQuickControlVisual>> m_visuals;
    QPointer<QQuickText> m_defaultLabel;

private:
    void watch(QQuickItem *item, bool on);

    QFont m_font;
    bool m_explicitFont = false;
    qreal m_padding = 0;
    qreal m_topPadding = -1;
    qreal m_leftPadding = -1;
    qreal m_rightPadding = -1;
    qreal m_bottomPadding = -1;
    bool m_hasTopPadding = false;
    bool m_hasLeftPadding = false;
    bool m_hasRightPadding = false;
    bool m_hasBottomPadding = false;
    qreal m_spacing = 0;
    bool m_hovered = false;
    bool m_hoverEnabled = true;
    bool m_visualFocus = false;
    Qt::FocusPolicy m_focusPolicy = Qt::NoFocus;
    QQuickItem *m_background = nullptr;
    QQuickItem *m_contentItem = nullptr;
    bool m_ownBackground = false;
    bool m_ownContent = false;
    bool m_backgroundHasWidth = false;
    bool m_backgroundHasHeight = false;
    bool m_inLayout = false;
};

// Label: text in the controls' font and colour.
class QQuickLabel : public QQuickText {
    Q_OBJECT
    Q_PROPERTY(QQuickItem *background READ background WRITE setBackground NOTIFY backgroundChanged)

public:
    explicit QQuickLabel(QQuickItem *parent = nullptr);
    QQuickItem *background() const { return m_background; }
    void setBackground(QQuickItem *background);

signals:
    void backgroundChanged() { emitSignal(&QQuickLabel::backgroundChanged); }

protected:
    void geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) override;

private:
    QPointer<QQuickItem> m_background;
};

// A control whose children go into its content item.
class QQuickPane : public QQuickControl {
    Q_OBJECT
    Q_PROPERTY(
        qreal contentWidth READ contentWidth WRITE setContentWidth RESET resetContentWidth NOTIFY contentWidthChanged)
    Q_PROPERTY(qreal contentHeight READ contentHeight WRITE setContentHeight RESET resetContentHeight NOTIFY
                   contentHeightChanged)
    Q_PROPERTY(QQmlListProperty<QObject> contentData READ contentData)
    Q_PROPERTY(QQmlListProperty<QQuickItem> contentChildren READ contentChildren NOTIFY contentChildrenChanged)
    Q_CLASSINFO("DefaultProperty", "contentData")

public:
    explicit QQuickPane(QQuickItem *parent = nullptr);
    ~QQuickPane() override;

    qreal contentWidth() const;
    void setContentWidth(qreal width);
    void resetContentWidth();
    qreal contentHeight() const;
    void setContentHeight(qreal height);
    void resetContentHeight();

    QQmlListProperty<QObject> contentData();
    QQmlListProperty<QQuickItem> contentChildren();

signals:
    void contentWidthChanged() { emitSignal(&QQuickPane::contentWidthChanged); }
    void contentHeightChanged() { emitSignal(&QQuickPane::contentHeightChanged); }
    void contentChildrenChanged() { emitSignal(&QQuickPane::contentChildrenChanged); }

protected:
    QSizeF implicitControlSize() const override;
    void itemImplicitWidthChanged(QQuickItem *item) override;
    void itemImplicitHeightChanged(QQuickItem *item) override;
    void itemChildAdded(QQuickItem *item, QQuickItem *child) override;
    void itemChildRemoved(QQuickItem *item, QQuickItem *child) override;
    void contentItemChange(QQuickItem *newItem, QQuickItem *oldItem) override;
    void contentSizeChange();
    void watchContainer(QQuickItem *container, bool on);
    void pickWatchedChild();
    // The item that the children of the pane go into.
    virtual QQuickItem *contentContainer() const;

private:
    static void contentDataAppend(QQmlListProperty<QObject> *prop, QObject *object);
    static qsizetype contentDataCount(QQmlListProperty<QObject> *prop);
    static QObject *contentDataAt(QQmlListProperty<QObject> *prop, qsizetype index);
    static void contentDataClear(QQmlListProperty<QObject> *prop);
    static qsizetype contentChildrenCount(QQmlListProperty<QQuickItem> *prop);
    static QQuickItem *contentChildrenAt(QQmlListProperty<QQuickItem> *prop, qsizetype index);

    qreal m_contentWidth = -1;
    qreal m_contentHeight = -1;
    QQuickItem *m_watchedChild = nullptr;
};

// Frame: a pane with a border.
class QQuickFrame : public QQuickPane {
    Q_OBJECT

public:
    explicit QQuickFrame(QQuickItem *parent = nullptr);
};

// GroupBox: a frame with a title.
class QQuickGroupBox : public QQuickFrame {
    Q_OBJECT
    Q_PROPERTY(QString title READ title WRITE setTitle NOTIFY titleChanged)
    Q_PROPERTY(QQuickItem *label READ label WRITE setLabel NOTIFY labelChanged)

public:
    explicit QQuickGroupBox(QQuickItem *parent = nullptr);
    QString title() const { return m_title; }
    void setTitle(const QString &title);
    QQuickItem *label() const { return m_label; }
    void setLabel(QQuickItem *label);

signals:
    void titleChanged() { emitSignal(&QQuickGroupBox::titleChanged); }
    void labelChanged() { emitSignal(&QQuickGroupBox::labelChanged); }

protected:
    void geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) override;
    QSizeF implicitControlSize() const override;

private:
    void layoutLabel();
    QString m_title;
    QPointer<QQuickItem> m_label;
    QPointer<QQuickText> m_defaultTitle;
};

// ToolBar: a pane for a row of tool buttons.
class QQuickToolBar : public QQuickPane {
    Q_OBJECT
    Q_PROPERTY(Position position READ position WRITE setPosition NOTIFY positionChanged)

public:
    enum Position { Header, Footer };
    Q_ENUM(Position)

    explicit QQuickToolBar(QQuickItem *parent = nullptr);
    Position position() const { return m_position; }
    void setPosition(Position position);

signals:
    void positionChanged() { emitSignal(&QQuickToolBar::positionChanged); }

private:
    Position m_position = Header;
};

// Page: a pane with a title, a header and a footer.
class QQuickPage : public QQuickPane {
    Q_OBJECT
    Q_PROPERTY(QString title READ title WRITE setTitle NOTIFY titleChanged)
    Q_PROPERTY(QQuickItem *header READ header WRITE setHeader NOTIFY headerChanged)
    Q_PROPERTY(QQuickItem *footer READ footer WRITE setFooter NOTIFY footerChanged)

public:
    explicit QQuickPage(QQuickItem *parent = nullptr);
    ~QQuickPage() override;
    QString title() const { return m_title; }
    void setTitle(const QString &title);
    QQuickItem *header() const { return m_header; }
    void setHeader(QQuickItem *header);
    QQuickItem *footer() const { return m_footer; }
    void setFooter(QQuickItem *footer);

signals:
    void titleChanged() { emitSignal(&QQuickPage::titleChanged); }
    void headerChanged() { emitSignal(&QQuickPage::headerChanged); }
    void footerChanged() { emitSignal(&QQuickPage::footerChanged); }

protected:
    QRectF contentRect() const override;
    QSizeF implicitControlSize() const override;
    void geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) override;
    void itemGeometryChanged(QQuickItem *item, const QRectF &oldGeometry) override;
    void itemImplicitHeightChanged(QQuickItem *item) override;

private:
    void setBar(QPointer<QQuickItem> &bar, QQuickItem *item);
    void layoutBars();
    QString m_title;
    QPointer<QQuickItem> m_header;
    QPointer<QQuickItem> m_footer;
};

// The ButtonGroup attached object.
class QQuickButtonGroupAttached : public QObject {
    Q_OBJECT
    Q_PROPERTY(QQuickButtonGroup *group READ group WRITE setGroup NOTIFY groupChanged)

public:
    explicit QQuickButtonGroupAttached(QObject *parent = nullptr);
    QQuickButtonGroup *group() const { return m_group; }
    void setGroup(QQuickButtonGroup *group);

signals:
    void groupChanged() { emitSignal(&QQuickButtonGroupAttached::groupChanged); }

private:
    QPointer<QQuickButtonGroup> m_group;
};

// ButtonGroup: makes a set of checkable buttons exclusive.
class QQuickButtonGroup : public QObject {
    Q_OBJECT
    Q_PROPERTY(
        QQuickAbstractButton *checkedButton READ checkedButton WRITE setCheckedButton NOTIFY checkedButtonChanged)
    Q_PROPERTY(QQmlListProperty<QQuickAbstractButton> buttons READ buttons NOTIFY buttonsChanged)
    Q_PROPERTY(bool exclusive READ isExclusive WRITE setExclusive NOTIFY exclusiveChanged)

public:
    explicit QQuickButtonGroup(QObject *parent = nullptr);
    ~QQuickButtonGroup() override;

    static QQuickButtonGroupAttached *qmlAttachedProperties(QObject *object);

    QQuickAbstractButton *checkedButton() const { return m_checkedButton; }
    void setCheckedButton(QQuickAbstractButton *button);
    QQmlListProperty<QQuickAbstractButton> buttons();
    bool isExclusive() const { return m_exclusive; }
    void setExclusive(bool exclusive);

    Q_INVOKABLE void addButton(QQuickAbstractButton *button);
    Q_INVOKABLE void removeButton(QQuickAbstractButton *button);

    void buttonToggled(QQuickAbstractButton *button);
    void buttonClicked(QQuickAbstractButton *button) { emit clicked(button); }

signals:
    void checkedButtonChanged() { emitSignal(&QQuickButtonGroup::checkedButtonChanged); }
    void buttonsChanged() { emitSignal(&QQuickButtonGroup::buttonsChanged); }
    void exclusiveChanged() { emitSignal(&QQuickButtonGroup::exclusiveChanged); }
    void clicked(QQuickAbstractButton *button) { emitSignal(&QQuickButtonGroup::clicked, button); }

private:
    static void buttonsAppend(QQmlListProperty<QQuickAbstractButton> *prop, QQuickAbstractButton *button);
    static qsizetype buttonsCount(QQmlListProperty<QQuickAbstractButton> *prop);
    static QQuickAbstractButton *buttonsAt(QQmlListProperty<QQuickAbstractButton> *prop, qsizetype index);
    static void buttonsClear(QQmlListProperty<QQuickAbstractButton> *prop);

    QList<QQuickAbstractButton *> m_buttons;
    QPointer<QQuickAbstractButton> m_checkedButton;
    bool m_exclusive = true;
};

// Action: a command that buttons and menu items can share.
class QQuickAction : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString text READ text WRITE setText NOTIFY textChanged)
    Q_PROPERTY(bool enabled READ isEnabled WRITE setEnabled RESET resetEnabled NOTIFY enabledChanged)
    Q_PROPERTY(bool checkable READ isCheckable WRITE setCheckable NOTIFY checkableChanged)
    Q_PROPERTY(bool checked READ isChecked WRITE setChecked NOTIFY checkedChanged)
    Q_PROPERTY(QVariant shortcut READ shortcut WRITE setShortcut NOTIFY shortcutChanged)

public:
    explicit QQuickAction(QObject *parent = nullptr);
    ~QQuickAction() override;

    QString text() const { return m_text; }
    void setText(const QString &text);
    bool isEnabled() const;
    void setEnabled(bool enabled);
    void resetEnabled();
    bool isCheckable() const { return m_checkable; }
    void setCheckable(bool checkable);
    bool isChecked() const { return m_checked; }
    void setChecked(bool checked);
    QVariant shortcut() const { return m_shortcut; }
    void setShortcut(const QVariant &shortcut);

    QObject *actionGroup() const { return m_group; }
    void setActionGroup(QObject *group);

    Q_INVOKABLE void toggle(QObject *source = nullptr);
    Q_INVOKABLE void trigger(QObject *source = nullptr);

signals:
    void textChanged(const QString &text) { emitSignal(&QQuickAction::textChanged, text); }
    void enabledChanged(bool enabled) { emitSignal(&QQuickAction::enabledChanged, enabled); }
    void checkableChanged(bool checkable) { emitSignal(&QQuickAction::checkableChanged, checkable); }
    void checkedChanged(bool checked) { emitSignal(&QQuickAction::checkedChanged, checked); }
    void shortcutChanged(const QVariant &shortcut) { emitSignal(&QQuickAction::shortcutChanged, shortcut); }
    void toggled(QObject *source) { emitSignal(&QQuickAction::toggled, source); }
    void triggered(QObject *source) { emitSignal(&QQuickAction::triggered, source); }

private:
    QString m_text;
    int m_enabled = -1;
    bool m_checkable = false;
    bool m_checked = false;
    QVariant m_shortcut;
    QPointer<QObject> m_group;
};

class QQuickActionGroup;

// The ActionGroup attached object.
class QQuickActionGroupAttached : public QObject {
    Q_OBJECT
    Q_PROPERTY(QQuickActionGroup *group READ group WRITE setGroup NOTIFY groupChanged)

public:
    explicit QQuickActionGroupAttached(QObject *parent = nullptr);
    QQuickActionGroup *group() const { return m_group; }
    void setGroup(QQuickActionGroup *group);

signals:
    void groupChanged() { emitSignal(&QQuickActionGroupAttached::groupChanged); }

private:
    QPointer<QQuickActionGroup> m_group;
};

// ActionGroup: a set of actions, by default exclusive.
class QQuickActionGroup : public QObject {
    Q_OBJECT
    Q_PROPERTY(QQuickAction *checkedAction READ checkedAction WRITE setCheckedAction NOTIFY checkedActionChanged)
    Q_PROPERTY(QQmlListProperty<QQuickAction> actions READ actions NOTIFY actionsChanged)
    Q_PROPERTY(bool exclusive READ isExclusive WRITE setExclusive NOTIFY exclusiveChanged)
    Q_PROPERTY(bool enabled READ isEnabled WRITE setEnabled NOTIFY enabledChanged)
    Q_CLASSINFO("DefaultProperty", "actions")

public:
    explicit QQuickActionGroup(QObject *parent = nullptr);
    ~QQuickActionGroup() override;

    static QQuickActionGroupAttached *qmlAttachedProperties(QObject *object);

    QQuickAction *checkedAction() const { return m_checkedAction; }
    void setCheckedAction(QQuickAction *action);
    QQmlListProperty<QQuickAction> actions();
    bool isExclusive() const { return m_exclusive; }
    void setExclusive(bool exclusive);
    bool isEnabled() const { return m_enabled; }
    void setEnabled(bool enabled);

    Q_INVOKABLE void addAction(QQuickAction *action);
    Q_INVOKABLE void removeAction(QQuickAction *action);

    void actionToggled(QQuickAction *action);

signals:
    void checkedActionChanged() { emitSignal(&QQuickActionGroup::checkedActionChanged); }
    void actionsChanged() { emitSignal(&QQuickActionGroup::actionsChanged); }
    void exclusiveChanged() { emitSignal(&QQuickActionGroup::exclusiveChanged); }
    void enabledChanged() { emitSignal(&QQuickActionGroup::enabledChanged); }
    void triggered(QQuickAction *action) { emitSignal(&QQuickActionGroup::triggered, action); }

private:
    static void actionsAppend(QQmlListProperty<QQuickAction> *prop, QQuickAction *action);
    static qsizetype actionsCount(QQmlListProperty<QQuickAction> *prop);
    static QQuickAction *actionsAt(QQmlListProperty<QQuickAction> *prop, qsizetype index);
    static void actionsClear(QQmlListProperty<QQuickAction> *prop);

    QList<QQuickAction *> m_actions;
    QPointer<QQuickAction> m_checkedAction;
    bool m_exclusive = true;
    bool m_enabled = true;
};

// The base of buttons: text, pressing, checking and clicking.
class QQuickAbstractButton : public QQuickControl {
    Q_OBJECT
    Q_PROPERTY(QString text READ text WRITE setText NOTIFY textChanged)
    Q_PROPERTY(bool down READ isDown WRITE setDown RESET resetDown NOTIFY downChanged)
    Q_PROPERTY(bool pressed READ isPressed NOTIFY pressedChanged)
    Q_PROPERTY(bool checked READ isChecked WRITE setChecked NOTIFY checkedChanged)
    Q_PROPERTY(bool checkable READ isCheckable WRITE setCheckable NOTIFY checkableChanged)
    Q_PROPERTY(bool autoExclusive READ autoExclusive WRITE setAutoExclusive NOTIFY autoExclusiveChanged)
    Q_PROPERTY(bool autoRepeat READ autoRepeat WRITE setAutoRepeat NOTIFY autoRepeatChanged)
    Q_PROPERTY(QQuickItem *indicator READ indicator WRITE setIndicator NOTIFY indicatorChanged)
    Q_PROPERTY(Display display READ display WRITE setDisplay NOTIFY displayChanged)
    Q_PROPERTY(qreal pressX READ pressX NOTIFY pressXChanged)
    Q_PROPERTY(qreal pressY READ pressY NOTIFY pressYChanged)
    Q_PROPERTY(QQuickAction *action READ action WRITE setAction NOTIFY actionChanged)

public:
    enum Display { IconOnly, TextOnly, TextBesideIcon, TextUnderIcon };
    Q_ENUM(Display)

    explicit QQuickAbstractButton(QQuickItem *parent = nullptr);
    ~QQuickAbstractButton() override;

    QString text() const { return m_text; }
    void setText(const QString &text);
    bool isDown() const;
    void setDown(bool down);
    void resetDown();
    bool isPressed() const { return m_pressed; }
    bool isChecked() const { return m_checked; }
    void setChecked(bool checked);
    bool isCheckable() const { return m_checkable; }
    void setCheckable(bool checkable);
    bool autoExclusive() const { return m_autoExclusive; }
    void setAutoExclusive(bool exclusive);
    bool autoRepeat() const { return m_autoRepeat; }
    void setAutoRepeat(bool repeat);
    QQuickItem *indicator() const { return m_indicator; }
    void setIndicator(QQuickItem *indicator);
    Display display() const { return m_display; }
    void setDisplay(Display display);
    qreal pressX() const { return m_pressPos.x(); }
    qreal pressY() const { return m_pressPos.y(); }

    QQuickButtonGroup *group() const { return m_group; }
    void setGroup(QQuickButtonGroup *group);
    QQuickAction *action() const { return m_action; }
    void setAction(QQuickAction *action);

    Q_INVOKABLE void toggle();
    Q_INVOKABLE void click();
    Q_INVOKABLE void animateClick();

signals:
    void textChanged() { emitSignal(&QQuickAbstractButton::textChanged); }
    void downChanged() { emitSignal(&QQuickAbstractButton::downChanged); }
    void pressedChanged() { emitSignal(&QQuickAbstractButton::pressedChanged); }
    void checkedChanged() { emitSignal(&QQuickAbstractButton::checkedChanged); }
    void checkableChanged() { emitSignal(&QQuickAbstractButton::checkableChanged); }
    void autoExclusiveChanged() { emitSignal(&QQuickAbstractButton::autoExclusiveChanged); }
    void autoRepeatChanged() { emitSignal(&QQuickAbstractButton::autoRepeatChanged); }
    void indicatorChanged() { emitSignal(&QQuickAbstractButton::indicatorChanged); }
    void displayChanged() { emitSignal(&QQuickAbstractButton::displayChanged); }
    void pressXChanged() { emitSignal(&QQuickAbstractButton::pressXChanged); }
    void pressYChanged() { emitSignal(&QQuickAbstractButton::pressYChanged); }
    void actionChanged() { emitSignal(&QQuickAbstractButton::actionChanged); }
    void pressed() { emitSignal(&QQuickAbstractButton::pressed); }
    void released() { emitSignal(&QQuickAbstractButton::released); }
    void canceled() { emitSignal(&QQuickAbstractButton::canceled); }
    void clicked() { emitSignal(&QQuickAbstractButton::clicked); }
    void pressAndHold() { emitSignal(&QQuickAbstractButton::pressAndHold); }
    void doubleClicked() { emitSignal(&QQuickAbstractButton::doubleClicked); }
    void toggled() { emitSignal(&QQuickAbstractButton::toggled); }

protected:
    // What a click does to the check state; check boxes go on to the next state.
    virtual void nextCheckState();
    virtual void buttonChange();
    bool indicatorShown() const;
    QRectF contentRect() const override;
    QSizeF implicitControlSize() const override;
    virtual void layoutIndicator();
    // Runs after a click: triggers the action.
    void clickDone();
    // The built-in label for the button's text.
    void useDefaultLabel(Qt::Alignment alignment);

    void geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;
    void mouseUngrabEvent() override;
    void keyPressEvent(QKeyEvent *event) override;
    void keyReleaseEvent(QKeyEvent *event) override;
    void itemImplicitWidthChanged(QQuickItem *item) override;
    void itemImplicitHeightChanged(QQuickItem *item) override;

    void setPressed(bool pressed, const QPointF &pos);
    void finishPress(bool inside);
    void uncheckExclusiveSiblings();

    QPointer<QQuickItem> m_indicator;
    bool m_ownIndicator = false;

private:
    QString m_text;
    int m_down = -1;
    bool m_pressed = false;
    bool m_checked = false;
    bool m_checkable = false;
    bool m_autoExclusive = false;
    bool m_autoRepeat = false;
    bool m_keyPressed = false;
    bool m_tracking = false;
    Display m_display = TextBesideIcon;
    QPointF m_pressPos;
    QPointer<QQuickButtonGroup> m_group;
    QPointer<QQuickAction> m_action;
    QTimer m_holdTimer;
    QTimer m_repeatTimer;
    bool m_wasHeld = false;
};

// Button: a push button.
class QQuickButton : public QQuickAbstractButton {
    Q_OBJECT
    Q_PROPERTY(bool flat READ isFlat WRITE setFlat NOTIFY flatChanged)
    Q_PROPERTY(bool highlighted READ isHighlighted WRITE setHighlighted NOTIFY highlightedChanged)

public:
    explicit QQuickButton(QQuickItem *parent = nullptr);
    bool isFlat() const { return m_flat; }
    void setFlat(bool flat);
    bool isHighlighted() const { return m_highlighted; }
    void setHighlighted(bool highlighted);

signals:
    void flatChanged() { emitSignal(&QQuickButton::flatChanged); }
    void highlightedChanged() { emitSignal(&QQuickButton::highlightedChanged); }

protected:
    void buttonChange() override;
    virtual void paintBackground(QPainter *painter, const QSizeF &size);
    QColor defaultLabelColor() const override;
    qreal m_radius = 3;

private:
    bool m_flat = false;
    bool m_highlighted = false;
};

// ToolButton: a flat button for tool bars.
class QQuickToolButton : public QQuickButton {
    Q_OBJECT

public:
    explicit QQuickToolButton(QQuickItem *parent = nullptr);
};

// RoundButton: a button with rounded corners.
class QQuickRoundButton : public QQuickButton {
    Q_OBJECT
    Q_PROPERTY(qreal radius READ radius WRITE setRadius RESET resetRadius NOTIFY radiusChanged)

public:
    explicit QQuickRoundButton(QQuickItem *parent = nullptr);
    qreal radius() const;
    void setRadius(qreal radius);
    void resetRadius();

signals:
    void radiusChanged() { emitSignal(&QQuickRoundButton::radiusChanged); }

protected:
    void paintBackground(QPainter *painter, const QSizeF &size) override;

private:
    qreal m_explicitRadius = -1;
};

// CheckBox: a box that can be checked, unchecked or partly checked.
class QQuickCheckBox : public QQuickAbstractButton {
    Q_OBJECT
    Q_PROPERTY(bool tristate READ isTristate WRITE setTristate NOTIFY tristateChanged)
    Q_PROPERTY(Qt::CheckState checkState READ checkState WRITE setCheckState NOTIFY checkStateChanged)

public:
    explicit QQuickCheckBox(QQuickItem *parent = nullptr);
    bool isTristate() const { return m_tristate; }
    void setTristate(bool tristate);
    Qt::CheckState checkState() const { return m_checkState; }
    void setCheckState(Qt::CheckState state);

signals:
    void tristateChanged() { emitSignal(&QQuickCheckBox::tristateChanged); }
    void checkStateChanged() { emitSignal(&QQuickCheckBox::checkStateChanged); }

protected:
    void nextCheckState() override;
    void buttonChange() override;

private:
    bool m_tristate = false;
    Qt::CheckState m_checkState = Qt::Unchecked;
    bool m_syncing = false;
};

// RadioButton: one choice of several.
class QQuickRadioButton : public QQuickAbstractButton {
    Q_OBJECT

public:
    explicit QQuickRadioButton(QQuickItem *parent = nullptr);
};

// Switch: an on and off toggle.
class QQuickSwitch : public QQuickAbstractButton {
    Q_OBJECT
    Q_PROPERTY(qreal position READ position WRITE setPosition NOTIFY positionChanged)
    Q_PROPERTY(qreal visualPosition READ visualPosition NOTIFY visualPositionChanged)

public:
    explicit QQuickSwitch(QQuickItem *parent = nullptr);
    qreal position() const { return m_position; }
    void setPosition(qreal position);
    qreal visualPosition() const;

signals:
    void positionChanged() { emitSignal(&QQuickSwitch::positionChanged); }
    void visualPositionChanged() { emitSignal(&QQuickSwitch::visualPositionChanged); }

protected:
    void buttonChange() override;

private:
    qreal m_position = 0;
};

// TabButton: a button in a TabBar.
class QQuickTabButton : public QQuickAbstractButton {
    Q_OBJECT

public:
    explicit QQuickTabButton(QQuickItem *parent = nullptr);

protected:
    void buttonChange() override;
};

// TabBar: a row of tab buttons with one current.
class QQuickTabBar : public QQuickControl {
    Q_OBJECT
    Q_PROPERTY(int count READ count NOTIFY countChanged)
    Q_PROPERTY(int currentIndex READ currentIndex WRITE setCurrentIndex NOTIFY currentIndexChanged)
    Q_PROPERTY(QQuickItem *currentItem READ currentItem NOTIFY currentItemChanged)
    Q_PROPERTY(Position position READ position WRITE setPosition NOTIFY positionChanged)
    Q_PROPERTY(QQmlListProperty<QObject> contentData READ contentData)
    Q_PROPERTY(QQmlListProperty<QQuickItem> contentChildren READ contentChildren NOTIFY contentChildrenChanged)
    Q_CLASSINFO("DefaultProperty", "contentData")

public:
    enum Position { Header, Footer };
    Q_ENUM(Position)

    explicit QQuickTabBar(QQuickItem *parent = nullptr);
    ~QQuickTabBar() override;

    int count() const;
    int currentIndex() const { return m_currentIndex; }
    void setCurrentIndex(int index);
    QQuickItem *currentItem() const;
    Position position() const { return m_position; }
    void setPosition(Position position);
    QQmlListProperty<QObject> contentData();
    QQmlListProperty<QQuickItem> contentChildren();

    Q_INVOKABLE QQuickItem *itemAt(int index) const;
    Q_INVOKABLE void addItem(QQuickItem *item);
    Q_INVOKABLE void removeItem(QQuickItem *item);

    Q_INVOKABLE void incrementCurrentIndex();
    Q_INVOKABLE void decrementCurrentIndex();

signals:
    void countChanged() { emitSignal(&QQuickTabBar::countChanged); }
    void currentIndexChanged() { emitSignal(&QQuickTabBar::currentIndexChanged); }
    void currentItemChanged() { emitSignal(&QQuickTabBar::currentItemChanged); }
    void positionChanged() { emitSignal(&QQuickTabBar::positionChanged); }
    void contentChildrenChanged() { emitSignal(&QQuickTabBar::contentChildrenChanged); }

protected:
    QSizeF implicitControlSize() const override;
    void geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) override;
    void itemImplicitWidthChanged(QQuickItem *item) override;
    void itemImplicitHeightChanged(QQuickItem *item) override;
    void itemDestroyed(QQuickItem *item) override;

private:
    static void contentDataAppend(QQmlListProperty<QObject> *prop, QObject *object);
    static qsizetype contentDataCount(QQmlListProperty<QObject> *prop);
    static QObject *contentDataAt(QQmlListProperty<QObject> *prop, qsizetype index);
    static qsizetype contentChildrenCount(QQmlListProperty<QQuickItem> *prop);
    static QQuickItem *contentChildrenAt(QQmlListProperty<QQuickItem> *prop, qsizetype index);
    void layoutTabs();
    void updateChecked();
    void buttonClicked(QQuickItem *item);

    QList<QQuickItem *> m_items;
    int m_currentIndex = -1;
    Position m_position = Header;
};

// The base of Slider, ProgressBar and SpinBox values.
class QQuickSlider : public QQuickControl {
    Q_OBJECT
    Q_PROPERTY(qreal from READ from WRITE setFrom NOTIFY fromChanged)
    Q_PROPERTY(qreal to READ to WRITE setTo NOTIFY toChanged)
    Q_PROPERTY(qreal value READ value WRITE setValue NOTIFY valueChanged)
    Q_PROPERTY(qreal position READ position NOTIFY positionChanged)
    Q_PROPERTY(qreal visualPosition READ visualPosition NOTIFY visualPositionChanged)
    Q_PROPERTY(qreal stepSize READ stepSize WRITE setStepSize NOTIFY stepSizeChanged)
    Q_PROPERTY(SnapMode snapMode READ snapMode WRITE setSnapMode NOTIFY snapModeChanged)
    Q_PROPERTY(bool pressed READ isPressed NOTIFY pressedChanged)
    Q_PROPERTY(Qt::Orientation orientation READ orientation WRITE setOrientation NOTIFY orientationChanged)
    Q_PROPERTY(bool horizontal READ isHorizontal NOTIFY orientationChanged)
    Q_PROPERTY(bool vertical READ isVertical NOTIFY orientationChanged)
    Q_PROPERTY(bool live READ live WRITE setLive NOTIFY liveChanged)
    Q_PROPERTY(QQuickItem *handle READ handle WRITE setHandle NOTIFY handleChanged)

public:
    enum SnapMode { NoSnap, SnapAlways, SnapOnRelease };
    Q_ENUM(SnapMode)

    explicit QQuickSlider(QQuickItem *parent = nullptr);

    qreal from() const { return m_from; }
    void setFrom(qreal from);
    qreal to() const { return m_to; }
    void setTo(qreal to);
    qreal value() const { return m_value; }
    void setValue(qreal value);
    qreal position() const;
    qreal visualPosition() const;
    qreal stepSize() const { return m_stepSize; }
    void setStepSize(qreal step);
    SnapMode snapMode() const { return m_snapMode; }
    void setSnapMode(SnapMode mode);
    bool isPressed() const { return m_pressed; }
    Qt::Orientation orientation() const { return m_orientation; }
    void setOrientation(Qt::Orientation orientation);
    bool isHorizontal() const { return m_orientation == Qt::Horizontal; }
    bool isVertical() const { return m_orientation == Qt::Vertical; }
    bool live() const { return m_live; }
    void setLive(bool live);
    QQuickItem *handle() const { return m_handle; }
    void setHandle(QQuickItem *handle);

    Q_INVOKABLE qreal valueAt(qreal position) const;
    Q_INVOKABLE void increase();
    Q_INVOKABLE void decrease();

signals:
    void fromChanged() { emitSignal(&QQuickSlider::fromChanged); }
    void toChanged() { emitSignal(&QQuickSlider::toChanged); }
    void valueChanged() { emitSignal(&QQuickSlider::valueChanged); }
    void positionChanged() { emitSignal(&QQuickSlider::positionChanged); }
    void visualPositionChanged() { emitSignal(&QQuickSlider::visualPositionChanged); }
    void stepSizeChanged() { emitSignal(&QQuickSlider::stepSizeChanged); }
    void snapModeChanged() { emitSignal(&QQuickSlider::snapModeChanged); }
    void pressedChanged() { emitSignal(&QQuickSlider::pressedChanged); }
    void orientationChanged() { emitSignal(&QQuickSlider::orientationChanged); }
    void liveChanged() { emitSignal(&QQuickSlider::liveChanged); }
    void handleChanged() { emitSignal(&QQuickSlider::handleChanged); }
    void moved() { emitSignal(&QQuickSlider::moved); }

protected:
    QSizeF implicitControlSize() const override;
    void geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseUngrabEvent() override;
    void keyPressEvent(QKeyEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;

private:
    qreal positionAt(const QPointF &point) const;
    qreal snapped(qreal value) const;
    void moveTo(qreal value);
    void layoutHandle();
    void positionChange(qreal oldPosition, qreal oldVisual);

    qreal m_from = 0;
    qreal m_to = 1;
    qreal m_value = 0;
    qreal m_stepSize = 0;
    qreal m_pressValue = 0;
    SnapMode m_snapMode = NoSnap;
    bool m_pressed = false;
    Qt::Orientation m_orientation = Qt::Horizontal;
    bool m_live = true;
    qreal m_pending = 0;
    QPointer<QQuickItem> m_handle;
    bool m_ownHandle = false;
};

// ProgressBar: how far an operation has got.
class QQuickProgressBar : public QQuickControl {
    Q_OBJECT
    Q_PROPERTY(qreal from READ from WRITE setFrom NOTIFY fromChanged)
    Q_PROPERTY(qreal to READ to WRITE setTo NOTIFY toChanged)
    Q_PROPERTY(qreal value READ value WRITE setValue NOTIFY valueChanged)
    Q_PROPERTY(qreal position READ position NOTIFY positionChanged)
    Q_PROPERTY(qreal visualPosition READ visualPosition NOTIFY visualPositionChanged)
    Q_PROPERTY(bool indeterminate READ isIndeterminate WRITE setIndeterminate NOTIFY indeterminateChanged)

public:
    explicit QQuickProgressBar(QQuickItem *parent = nullptr);

    qreal from() const { return m_from; }
    void setFrom(qreal from);
    qreal to() const { return m_to; }
    void setTo(qreal to);
    qreal value() const { return m_value; }
    void setValue(qreal value);
    qreal position() const;
    qreal visualPosition() const;
    bool isIndeterminate() const { return m_indeterminate; }
    void setIndeterminate(bool indeterminate);

signals:
    void fromChanged() { emitSignal(&QQuickProgressBar::fromChanged); }
    void toChanged() { emitSignal(&QQuickProgressBar::toChanged); }
    void valueChanged() { emitSignal(&QQuickProgressBar::valueChanged); }
    void positionChanged() { emitSignal(&QQuickProgressBar::positionChanged); }
    void visualPositionChanged() { emitSignal(&QQuickProgressBar::visualPositionChanged); }
    void indeterminateChanged() { emitSignal(&QQuickProgressBar::indeterminateChanged); }

private:
    void rangeChange(qreal oldPosition);
    void tick();

    qreal m_from = 0;
    qreal m_to = 1;
    qreal m_value = 0;
    bool m_indeterminate = false;
    qreal m_phase = 0;
    QTimer m_timer;
};

// BusyIndicator: shows that something is in progress.
class QQuickBusyIndicator : public QQuickControl {
    Q_OBJECT
    Q_PROPERTY(bool running READ isRunning WRITE setRunning NOTIFY runningChanged)

public:
    explicit QQuickBusyIndicator(QQuickItem *parent = nullptr);
    bool isRunning() const { return m_running; }
    void setRunning(bool running);

signals:
    void runningChanged() { emitSignal(&QQuickBusyIndicator::runningChanged); }

protected:
    void itemChange(ItemChange change, const ItemChangeData &value) override;

private:
    void updateTimer();
    bool m_running = true;
    int m_step = 0;
    QTimer m_timer;
};

// The up and down parts of a SpinBox.
class QQuickSpinButton : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool pressed READ isPressed WRITE setPressed NOTIFY pressedChanged)
    Q_PROPERTY(bool hovered READ isHovered NOTIFY hoveredChanged)
    Q_PROPERTY(QQuickItem *indicator READ indicator WRITE setIndicator NOTIFY indicatorChanged)

public:
    explicit QQuickSpinButton(QObject *parent = nullptr);
    bool isPressed() const { return m_pressed; }
    void setPressed(bool pressed);
    bool isHovered() const { return m_hovered; }
    void setHovered(bool hovered);
    QQuickItem *indicator() const { return m_indicator; }
    void setIndicator(QQuickItem *indicator);
    bool ownIndicator = false;

signals:
    void pressedChanged() { emitSignal(&QQuickSpinButton::pressedChanged); }
    void hoveredChanged() { emitSignal(&QQuickSpinButton::hoveredChanged); }
    void indicatorChanged() { emitSignal(&QQuickSpinButton::indicatorChanged); }

private:
    bool m_pressed = false;
    bool m_hovered = false;
    QPointer<QQuickItem> m_indicator;
};

// SpinBox: a whole number with up and down buttons.
class QQuickSpinBox : public QQuickControl {
    Q_OBJECT
    Q_PROPERTY(int from READ from WRITE setFrom NOTIFY fromChanged)
    Q_PROPERTY(int to READ to WRITE setTo NOTIFY toChanged)
    Q_PROPERTY(int value READ value WRITE setValue NOTIFY valueChanged)
    Q_PROPERTY(int stepSize READ stepSize WRITE setStepSize NOTIFY stepSizeChanged)
    Q_PROPERTY(bool editable READ isEditable WRITE setEditable NOTIFY editableChanged)
    Q_PROPERTY(bool wrap READ wrap WRITE setWrap NOTIFY wrapChanged)
    Q_PROPERTY(QString displayText READ displayText NOTIFY displayTextChanged)
    Q_PROPERTY(QQuickSpinButton *up READ up CONSTANT)
    Q_PROPERTY(QQuickSpinButton *down READ down CONSTANT)

public:
    explicit QQuickSpinBox(QQuickItem *parent = nullptr);

    int from() const { return m_from; }
    void setFrom(int from);
    int to() const { return m_to; }
    void setTo(int to);
    int value() const { return m_value; }
    void setValue(int value);
    int stepSize() const { return m_stepSize; }
    void setStepSize(int step);
    bool isEditable() const { return m_editable; }
    void setEditable(bool editable);
    bool wrap() const { return m_wrap; }
    void setWrap(bool wrap);
    QString displayText() const;
    QQuickSpinButton *up() const { return m_up; }
    QQuickSpinButton *down() const { return m_down; }

    Q_INVOKABLE void increase();
    Q_INVOKABLE void decrease();

signals:
    void fromChanged() { emitSignal(&QQuickSpinBox::fromChanged); }
    void toChanged() { emitSignal(&QQuickSpinBox::toChanged); }
    void valueChanged() { emitSignal(&QQuickSpinBox::valueChanged); }
    void stepSizeChanged() { emitSignal(&QQuickSpinBox::stepSizeChanged); }
    void editableChanged() { emitSignal(&QQuickSpinBox::editableChanged); }
    void wrapChanged() { emitSignal(&QQuickSpinBox::wrapChanged); }
    void displayTextChanged() { emitSignal(&QQuickSpinBox::displayTextChanged); }
    void valueModified() { emitSignal(&QQuickSpinBox::valueModified); }

protected:
    QRectF contentRect() const override;
    QSizeF implicitControlSize() const override;
    void geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseUngrabEvent() override;
    void keyPressEvent(QKeyEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;
    void focusOutEvent(QFocusEvent *event) override;

private:
    int bounded(int value) const;
    void step(int steps);
    void layoutIndicators();
    void commitText();
    QRectF upRect() const;
    QRectF downRect() const;

    int m_from = 0;
    int m_to = 99;
    int m_value = 0;
    int m_stepSize = 1;
    bool m_editable = false;
    bool m_wrap = false;
    QQuickSpinButton *m_up;
    QQuickSpinButton *m_down;
    QTimer m_repeatTimer;
    int m_repeatStep = 0;
    QPointer<QQuickTextInput> m_input;
};

// TextField: a one line text input with a background and placeholder text.
class QQuickTextField : public QQuickTextInput, public QQuickItemChangeListener {
    Q_OBJECT
    Q_PROPERTY(QString placeholderText READ placeholderText WRITE setPlaceholderText NOTIFY placeholderTextChanged)
    Q_PROPERTY(QColor placeholderTextColor READ placeholderTextColor WRITE setPlaceholderTextColor NOTIFY
                   placeholderTextColorChanged)
    Q_PROPERTY(QQuickItem *background READ background WRITE setBackground NOTIFY backgroundChanged)
    Q_PROPERTY(bool hovered READ isHovered NOTIFY hoveredChanged)
    Q_PROPERTY(bool hoverEnabled READ hoverEnabled WRITE setHoverEnabled NOTIFY hoverEnabledChanged)

public:
    explicit QQuickTextField(QQuickItem *parent = nullptr);
    ~QQuickTextField() override;

    QString placeholderText() const { return m_placeholder; }
    void setPlaceholderText(const QString &text);
    QColor placeholderTextColor() const { return m_placeholderColor; }
    void setPlaceholderTextColor(const QColor &color);
    QQuickItem *background() const { return m_background; }
    void setBackground(QQuickItem *background);
    bool isHovered() const { return m_hovered; }
    bool hoverEnabled() const { return acceptHoverEvents(); }
    void setHoverEnabled(bool enabled);

signals:
    void placeholderTextChanged() { emitSignal(&QQuickTextField::placeholderTextChanged); }
    void placeholderTextColorChanged() { emitSignal(&QQuickTextField::placeholderTextColorChanged); }
    void backgroundChanged() { emitSignal(&QQuickTextField::backgroundChanged); }
    void hoveredChanged() { emitSignal(&QQuickTextField::hoveredChanged); }
    void hoverEnabledChanged() { emitSignal(&QQuickTextField::hoverEnabledChanged); }

protected:
    void geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) override;
    void hoverEnterEvent(QHoverEvent *event) override;
    void hoverLeaveEvent(QHoverEvent *event) override;
    void itemImplicitWidthChanged(QQuickItem *item) override;
    void itemImplicitHeightChanged(QQuickItem *item) override;

private:
    void layoutParts();
    void updatePlaceholder();
    void updateImplicitSize();

    QString m_placeholder;
    QColor m_placeholderColor;
    QPointer<QQuickItem> m_background;
    QPointer<QQuickText> m_placeholderItem;
    bool m_ownBackground = false;
    bool m_hovered = false;
};
