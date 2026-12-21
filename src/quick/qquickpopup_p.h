// MIT License - see LICENSE
#pragma once

#include "qquickcontrol_p.h"
#include "qquickwindowmodule_p.h"

#include <QtQml/qqmlparserstatus.h>

class QQuickPopup;
class QQuickOverlayAttached;
class QQmlComponent;

// The Overlay attached object: finds the overlay of the window that an item or a popup is in.
class QQuickOverlayAttached : public QObject {
    Q_OBJECT
    Q_PROPERTY(QQuickItem *overlay READ overlay NOTIFY overlayChanged)

public:
    explicit QQuickOverlayAttached(QObject *object);
    QQuickItem *overlay() const;

signals:
    void overlayChanged() { emitSignal(&QQuickOverlayAttached::overlayChanged); }

private:
    void follow();
    QMetaObject::Connection m_windowConnection;
};

// The layer above a window's content that holds the open popups.
class QQuickOverlay : public QQuickPaintedItem, public QQuickItemChangeListener {
    Q_OBJECT

public:
    explicit QQuickOverlay(QQuickItem *parent);
    ~QQuickOverlay() override;

    // The overlay of \a window, made on first use.
    static QQuickOverlay *overlay(QQuickWindow *window);
    static QQuickOverlayAttached *qmlAttachedProperties(QObject *object);

    void addPopup(QQuickPopup *popup);
    void removePopup(QQuickPopup *popup);
    void paint(QPainter *painter) override;

protected:
    void mousePressEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;
    void itemGeometryChanged(QQuickItem *item, const QRectF &oldGeometry) override;

private:
    void updateState();
    QList<QPointer<QQuickPopup>> m_popups;
};

// The item a popup shows: a page with the popup's background, content, header and footer.
class QQuickPopupItem : public QQuickPage {
public:
    explicit QQuickPopupItem(QQuickPopup *popup);

protected:
    void keyPressEvent(QKeyEvent *event) override;
    void itemChange(ItemChange change, const ItemChangeData &value) override;

private:
    QQuickPopup *m_popup;
};

// The anchors of a popup: it can be centered, and nothing else.
class QQuickPopupAnchors : public QObject {
    Q_OBJECT
    Q_PROPERTY(QQuickItem *centerIn READ centerIn WRITE setCenterIn RESET resetCenterIn NOTIFY centerInChanged)

public:
    explicit QQuickPopupAnchors(QObject *popup) : QObject(popup) {}
    QQuickItem *centerIn() const { return m_centerIn; }
    void setCenterIn(QQuickItem *item);
    void resetCenterIn() { setCenterIn(nullptr); }

signals:
    void centerInChanged() { emitSignal(&QQuickPopupAnchors::centerInChanged); }

private:
    QPointer<QQuickItem> m_centerIn;
};

// Places an open popup again when the item it is placed by moves, by itself or with an ancestor.
class QQuickPopupFollower : public QQuickItemChangeListener {
public:
    explicit QQuickPopupFollower(QQuickPopup *popup) : m_popup(popup) {}
    ~QQuickPopupFollower() override { follow(nullptr); }
    QQuickPopupFollower(const QQuickPopupFollower &) = delete;
    QQuickPopupFollower &operator=(const QQuickPopupFollower &) = delete;

    void follow(QQuickItem *item);
    void itemGeometryChanged(QQuickItem *item, const QRectF &oldGeometry) override;
    void itemParentChanged(QQuickItem *item, QQuickItem *parent) override;
    void itemDestroyed(QQuickItem *item) override;

private:
    QQuickPopup *m_popup;
    QList<QQuickItem *> m_chain; // the item and its ancestors
};

// Popup: content shown above the rest of a window.
class QQuickPopup : public QObject, public QQmlParserStatus {
    Q_OBJECT
    Q_PROPERTY(qreal x READ x WRITE setX NOTIFY xChanged)
    Q_PROPERTY(qreal y READ y WRITE setY NOTIFY yChanged)
    Q_PROPERTY(qreal z READ z WRITE setZ NOTIFY zChanged)
    Q_PROPERTY(qreal width READ width WRITE setWidth RESET resetWidth NOTIFY widthChanged)
    Q_PROPERTY(qreal height READ height WRITE setHeight RESET resetHeight NOTIFY heightChanged)
    Q_PROPERTY(qreal implicitWidth READ implicitWidth WRITE setImplicitWidth NOTIFY implicitWidthChanged)
    Q_PROPERTY(qreal implicitHeight READ implicitHeight WRITE setImplicitHeight NOTIFY implicitHeightChanged)
    Q_PROPERTY(qreal contentWidth READ contentWidth WRITE setContentWidth NOTIFY contentWidthChanged)
    Q_PROPERTY(qreal contentHeight READ contentHeight WRITE setContentHeight NOTIFY contentHeightChanged)
    Q_PROPERTY(qreal availableWidth READ availableWidth NOTIFY availableWidthChanged)
    Q_PROPERTY(qreal availableHeight READ availableHeight NOTIFY availableHeightChanged)
    Q_PROPERTY(qreal padding READ padding WRITE setPadding NOTIFY paddingChanged)
    Q_PROPERTY(qreal topPadding READ topPadding WRITE setTopPadding NOTIFY paddingChanged)
    Q_PROPERTY(qreal leftPadding READ leftPadding WRITE setLeftPadding NOTIFY paddingChanged)
    Q_PROPERTY(qreal rightPadding READ rightPadding WRITE setRightPadding NOTIFY paddingChanged)
    Q_PROPERTY(qreal bottomPadding READ bottomPadding WRITE setBottomPadding NOTIFY paddingChanged)
    Q_PROPERTY(qreal margins READ margins WRITE setMargins NOTIFY marginsChanged)
    Q_PROPERTY(QQuickPopupAnchors *anchors READ anchors CONSTANT)
    Q_PROPERTY(QFont font READ font WRITE setFont NOTIFY fontChanged)
    Q_PROPERTY(qreal opacity READ opacity WRITE setOpacity NOTIFY opacityChanged)
    Q_PROPERTY(QQuickItem *parent READ visualParent WRITE setParentItem NOTIFY parentChanged)
    Q_PROPERTY(QQuickItem *background READ background WRITE setBackground NOTIFY backgroundChanged)
    Q_PROPERTY(QQuickItem *contentItem READ contentItem WRITE setContentItem NOTIFY contentItemChanged)
    Q_PROPERTY(QQmlListProperty<QObject> contentData READ contentData)
    Q_PROPERTY(QQmlListProperty<QQuickItem> contentChildren READ contentChildren NOTIFY contentChildrenChanged)
    Q_PROPERTY(bool visible READ isVisible WRITE setVisible NOTIFY visibleChanged)
    Q_PROPERTY(bool opened READ isOpened NOTIFY openedChanged)
    Q_PROPERTY(bool modal READ isModal WRITE setModal NOTIFY modalChanged)
    Q_PROPERTY(bool dim READ dim WRITE setDim RESET resetDim NOTIFY dimChanged)
    Q_PROPERTY(bool focus READ hasFocus WRITE setFocus NOTIFY focusChanged)
    Q_PROPERTY(bool activeFocus READ hasActiveFocus NOTIFY activeFocusChanged)
    Q_PROPERTY(int closePolicy READ closePolicy WRITE setClosePolicy RESET resetClosePolicy NOTIFY closePolicyChanged)
    Q_CLASSINFO("DefaultProperty", "contentData")

public:
    enum ClosePolicyFlag {
        NoAutoClose = 0x00,
        CloseOnPressOutside = 0x01,
        CloseOnPressOutsideParent = 0x02,
        CloseOnReleaseOutside = 0x04,
        CloseOnReleaseOutsideParent = 0x08,
        CloseOnEscape = 0x10
    };
    Q_ENUM(ClosePolicyFlag)

    explicit QQuickPopup(QObject *parent = nullptr);
    ~QQuickPopup() override;

    // Where the popup is in its parent: what was set, unless its margins or anchors.centerIn put it elsewhere.
    qreal x() const { return m_effective.x(); }
    void setX(qreal x);
    qreal y() const { return m_effective.y(); }
    void setY(qreal y);
    qreal z() const { return m_z; }
    void setZ(qreal z);
    qreal width() const;
    void setWidth(qreal width);
    void resetWidth();
    qreal height() const;
    void setHeight(qreal height);
    void resetHeight();
    qreal implicitWidth() const;
    void setImplicitWidth(qreal width);
    qreal implicitHeight() const;
    void setImplicitHeight(qreal height);
    qreal contentWidth() const;
    void setContentWidth(qreal width);
    qreal contentHeight() const;
    void setContentHeight(qreal height);
    qreal availableWidth() const;
    qreal availableHeight() const;
    qreal padding() const;
    void setPadding(qreal padding);
    qreal topPadding() const;
    void setTopPadding(qreal padding);
    qreal leftPadding() const;
    void setLeftPadding(qreal padding);
    qreal rightPadding() const;
    void setRightPadding(qreal padding);
    qreal bottomPadding() const;
    void setBottomPadding(qreal padding);
    qreal margins() const { return m_margins; }
    void setMargins(qreal margins);
    QQuickPopupAnchors *anchors();
    QFont font() const;
    void setFont(const QFont &font);
    qreal opacity() const;
    void setOpacity(qreal opacity);
    QQuickItem *parentItem() const { return m_parentItem; }
    void setParentItem(QQuickItem *parent);
    // The item the popup is placed in: the one that was set, or the one the popup was made in.
    QQuickItem *visualParent() const;
    QQuickItem *background() const;
    void setBackground(QQuickItem *background);
    QQuickItem *contentItem() const;
    void setContentItem(QQuickItem *item);
    QQmlListProperty<QObject> contentData();
    QQmlListProperty<QQuickItem> contentChildren();
    bool isVisible() const { return m_visible; }
    void setVisible(bool visible);
    bool isOpened() const { return m_visible; }
    bool isModal() const { return m_modal; }
    void setModal(bool modal);
    bool dim() const { return m_hasDim ? m_dim : m_modal; }
    void setDim(bool dim);
    void resetDim();
    bool hasFocus() const { return m_focus; }
    void setFocus(bool focus);
    bool hasActiveFocus() const;
    int closePolicy() const { return m_closePolicy; }
    void setClosePolicy(int policy);
    void resetClosePolicy();

    // The item that shows the popup.
    QQuickPopupItem *popupItem() const { return m_item; }
    // Closes the popup the way its close policy asks for; dialogs reject.
    virtual void closeByPolicy();
    // Places the popup item in the overlay.
    virtual void reposition();

    Q_INVOKABLE void open();
    Q_INVOKABLE void close();
    Q_INVOKABLE void forceActiveFocus();

    void classBegin() override;
    void componentComplete() override;

signals:
    void xChanged() { emitSignal(&QQuickPopup::xChanged); }
    void yChanged() { emitSignal(&QQuickPopup::yChanged); }
    void zChanged() { emitSignal(&QQuickPopup::zChanged); }
    void widthChanged() { emitSignal(&QQuickPopup::widthChanged); }
    void heightChanged() { emitSignal(&QQuickPopup::heightChanged); }
    void implicitWidthChanged() { emitSignal(&QQuickPopup::implicitWidthChanged); }
    void implicitHeightChanged() { emitSignal(&QQuickPopup::implicitHeightChanged); }
    void contentWidthChanged() { emitSignal(&QQuickPopup::contentWidthChanged); }
    void contentHeightChanged() { emitSignal(&QQuickPopup::contentHeightChanged); }
    void availableWidthChanged() { emitSignal(&QQuickPopup::availableWidthChanged); }
    void availableHeightChanged() { emitSignal(&QQuickPopup::availableHeightChanged); }
    void paddingChanged() { emitSignal(&QQuickPopup::paddingChanged); }
    void marginsChanged() { emitSignal(&QQuickPopup::marginsChanged); }
    void fontChanged() { emitSignal(&QQuickPopup::fontChanged); }
    void opacityChanged() { emitSignal(&QQuickPopup::opacityChanged); }
    void parentChanged() { emitSignal(&QQuickPopup::parentChanged); }
    void backgroundChanged() { emitSignal(&QQuickPopup::backgroundChanged); }
    void contentItemChanged() { emitSignal(&QQuickPopup::contentItemChanged); }
    void contentChildrenChanged() { emitSignal(&QQuickPopup::contentChildrenChanged); }
    void visibleChanged() { emitSignal(&QQuickPopup::visibleChanged); }
    void openedChanged() { emitSignal(&QQuickPopup::openedChanged); }
    void modalChanged() { emitSignal(&QQuickPopup::modalChanged); }
    void dimChanged() { emitSignal(&QQuickPopup::dimChanged); }
    void focusChanged() { emitSignal(&QQuickPopup::focusChanged); }
    void activeFocusChanged() { emitSignal(&QQuickPopup::activeFocusChanged); }
    void closePolicyChanged() { emitSignal(&QQuickPopup::closePolicyChanged); }
    void aboutToShow() { emitSignal(&QQuickPopup::aboutToShow); }
    void aboutToHide() { emitSignal(&QQuickPopup::aboutToHide); }
    void opened() { emitSignal(&QQuickPopup::opened); }
    void closed() { emitSignal(&QQuickPopup::closed); }

protected:
    // Makes x and y read as they were set, for a popup that places itself.
    void showRequestedPosition() { setEffectivePosition(QPointF(m_x, m_y)); }

    QQuickPopupItem *m_item;

private:
    void sizeChange();
    void setEffectivePosition(const QPointF &position);
    bool isCentered() const { return m_anchors && m_anchors->centerIn(); }

    QQuickPopupAnchors *m_anchors = nullptr;
    QQuickPopupFollower m_follower;
    QPointF m_effective; // what x and y read as
    qreal m_x = 0;
    qreal m_y = 0;
    qreal m_z = 0;
    qreal m_width = -1;
    qreal m_height = -1;
    qreal m_margins = -1;
    QPointer<QQuickItem> m_parentItem;
    QPointer<QQuickOverlay> m_overlay;
    bool m_visible = false;
    bool m_pendingVisible = false;
    bool m_complete = true;
    bool m_modal = false;
    bool m_dim = false;
    bool m_hasDim = false;
    bool m_focus = false;
    int m_closePolicy = CloseOnEscape | CloseOnPressOutside;
    QMetaObject::Connection m_parentConnection;
};

// The row of standard buttons at the foot of a dialog.
class QQuickDialogButtonRow : public QQuickItem, public QQuickItemChangeListener {
public:
    explicit QQuickDialogButtonRow(QQuickItem *parent = nullptr);
    ~QQuickDialogButtonRow() override;
    void setButtons(const QList<QQuickButton *> &buttons);

protected:
    void geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) override;
    void itemImplicitWidthChanged(QQuickItem *item) override;
    void itemImplicitHeightChanged(QQuickItem *item) override;

private:
    void relayout();
    QList<QQuickButton *> m_buttons;
};

// Dialog: a popup with a title and standard buttons.
class QQuickDialog : public QQuickPopup {
    Q_OBJECT
    Q_PROPERTY(QString title READ title WRITE setTitle NOTIFY titleChanged)
    Q_PROPERTY(QQuickItem *header READ header WRITE setHeader NOTIFY headerChanged)
    Q_PROPERTY(QQuickItem *footer READ footer WRITE setFooter NOTIFY footerChanged)
    Q_PROPERTY(int standardButtons READ standardButtons WRITE setStandardButtons NOTIFY standardButtonsChanged)
    Q_PROPERTY(int result READ result WRITE setResult NOTIFY resultChanged)

public:
    enum StandardButton {
        NoButton = 0x00000000,
        Ok = 0x00000400,
        Save = 0x00000800,
        SaveAll = 0x00001000,
        Open = 0x00002000,
        Yes = 0x00004000,
        YesToAll = 0x00008000,
        No = 0x00010000,
        NoToAll = 0x00020000,
        Abort = 0x00040000,
        Retry = 0x00080000,
        Ignore = 0x00100000,
        Close = 0x00200000,
        Cancel = 0x00400000,
        Discard = 0x00800000,
        Help = 0x01000000,
        Apply = 0x02000000,
        Reset = 0x04000000,
        RestoreDefaults = 0x08000000
    };
    Q_ENUM(StandardButton)
    enum DialogCode { Rejected, Accepted };
    Q_ENUM(DialogCode)

    explicit QQuickDialog(QObject *parent = nullptr);

    QString title() const { return m_title; }
    void setTitle(const QString &title);
    QQuickItem *header() const;
    void setHeader(QQuickItem *header);
    QQuickItem *footer() const;
    void setFooter(QQuickItem *footer);
    int standardButtons() const { return m_standardButtons; }
    void setStandardButtons(int buttons);
    int result() const { return m_result; }
    void setResult(int result);

    // The button made for \a which, or null.
    Q_INVOKABLE QQuickButton *standardButton(int which) const;

    void closeByPolicy() override;

    Q_INVOKABLE void accept();
    Q_INVOKABLE void reject();
    Q_INVOKABLE void done(int result);

signals:
    void titleChanged() { emitSignal(&QQuickDialog::titleChanged); }
    void headerChanged() { emitSignal(&QQuickDialog::headerChanged); }
    void footerChanged() { emitSignal(&QQuickDialog::footerChanged); }
    void standardButtonsChanged() { emitSignal(&QQuickDialog::standardButtonsChanged); }
    void resultChanged() { emitSignal(&QQuickDialog::resultChanged); }
    void accepted() { emitSignal(&QQuickDialog::accepted); }
    void rejected() { emitSignal(&QQuickDialog::rejected); }
    void applied() { emitSignal(&QQuickDialog::applied); }
    void reset() { emitSignal(&QQuickDialog::reset); }
    void discarded() { emitSignal(&QQuickDialog::discarded); }
    void helpRequested() { emitSignal(&QQuickDialog::helpRequested); }

private:
    void buttonClicked(int which);

    QString m_title;
    QPointer<QQuickText> m_titleLabel;
    QPointer<QQuickDialogButtonRow> m_buttonBox;
    QMap<int, QPointer<QQuickButton>> m_buttons;
    int m_standardButtons = NoButton;
    int m_result = Rejected;
};

class QQuickComboBox;

// The list a ComboBox shows in its popup.
class QQuickComboList : public QQuickPaintedItem {
public:
    explicit QQuickComboList(QQuickComboBox *combo);
    void paint(QPainter *painter) override;
    qreal rowHeight() const;
    void updateSize();

protected:
    void mousePressEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void hoverMoveEvent(QHoverEvent *event) override;
    void hoverLeaveEvent(QHoverEvent *event) override;

private:
    int rowAt(qreal y) const;
    QQuickComboBox *m_combo;
};

// ComboBox: picks one entry of a model from a drop-down list.
class QQuickComboBox : public QQuickControl {
    Q_OBJECT
    Q_PROPERTY(QVariant model READ model WRITE setModel NOTIFY modelChanged)
    Q_PROPERTY(int count READ count NOTIFY countChanged)
    Q_PROPERTY(int currentIndex READ currentIndex WRITE setCurrentIndex NOTIFY currentIndexChanged)
    Q_PROPERTY(int highlightedIndex READ highlightedIndex NOTIFY highlightedIndexChanged)
    Q_PROPERTY(QString currentText READ currentText NOTIFY currentTextChanged)
    Q_PROPERTY(QVariant currentValue READ currentValue NOTIFY currentValueChanged)
    Q_PROPERTY(
        QString displayText READ displayText WRITE setDisplayText RESET resetDisplayText NOTIFY displayTextChanged)
    Q_PROPERTY(QString textRole READ textRole WRITE setTextRole NOTIFY textRoleChanged)
    Q_PROPERTY(QString valueRole READ valueRole WRITE setValueRole NOTIFY valueRoleChanged)
    Q_PROPERTY(bool pressed READ isPressed NOTIFY pressedChanged)
    Q_PROPERTY(bool down READ isDown WRITE setDown RESET resetDown NOTIFY downChanged)
    Q_PROPERTY(bool flat READ isFlat WRITE setFlat NOTIFY flatChanged)
    Q_PROPERTY(QQuickItem *indicator READ indicator WRITE setIndicator NOTIFY indicatorChanged)
    Q_PROPERTY(QQuickPopup *popup READ popup CONSTANT)

public:
    explicit QQuickComboBox(QQuickItem *parent = nullptr);
    ~QQuickComboBox() override;

    QVariant model() const { return m_model; }
    void setModel(const QVariant &model);
    int count() const { return static_cast<int>(m_entries.size()); }
    int currentIndex() const { return m_currentIndex; }
    void setCurrentIndex(int index);
    int highlightedIndex() const { return m_highlightedIndex; }
    void setHighlightedIndex(int index);
    QString currentText() const { return textAt(m_currentIndex); }
    QVariant currentValue() const { return valueAt(m_currentIndex); }
    QString displayText() const;
    void setDisplayText(const QString &text);
    void resetDisplayText();
    QString textRole() const { return m_textRole; }
    void setTextRole(const QString &role);
    QString valueRole() const { return m_valueRole; }
    void setValueRole(const QString &role);
    bool isPressed() const { return m_pressed; }
    bool isDown() const;
    void setDown(bool down);
    void resetDown();
    bool isFlat() const { return m_flat; }
    void setFlat(bool flat);
    QQuickItem *indicator() const { return m_indicator; }
    void setIndicator(QQuickItem *indicator);
    QQuickPopup *popup() const { return m_popup; }

    Q_INVOKABLE QString textAt(int index) const;
    Q_INVOKABLE QVariant valueAt(int index) const;
    Q_INVOKABLE int find(const QString &text) const;
    Q_INVOKABLE int indexOfValue(const QVariant &value) const;
    Q_INVOKABLE void incrementCurrentIndex();
    Q_INVOKABLE void decrementCurrentIndex();

    // Makes \a index current as the user's choice.
    void activate(int index);

signals:
    void modelChanged() { emitSignal(&QQuickComboBox::modelChanged); }
    void countChanged() { emitSignal(&QQuickComboBox::countChanged); }
    void currentIndexChanged() { emitSignal(&QQuickComboBox::currentIndexChanged); }
    void highlightedIndexChanged() { emitSignal(&QQuickComboBox::highlightedIndexChanged); }
    void currentTextChanged() { emitSignal(&QQuickComboBox::currentTextChanged); }
    void currentValueChanged() { emitSignal(&QQuickComboBox::currentValueChanged); }
    void displayTextChanged() { emitSignal(&QQuickComboBox::displayTextChanged); }
    void textRoleChanged() { emitSignal(&QQuickComboBox::textRoleChanged); }
    void valueRoleChanged() { emitSignal(&QQuickComboBox::valueRoleChanged); }
    void pressedChanged() { emitSignal(&QQuickComboBox::pressedChanged); }
    void downChanged() { emitSignal(&QQuickComboBox::downChanged); }
    void flatChanged() { emitSignal(&QQuickComboBox::flatChanged); }
    void indicatorChanged() { emitSignal(&QQuickComboBox::indicatorChanged); }
    void activated(int index) { emitSignal(&QQuickComboBox::activated, index); }
    void highlighted(int index) { emitSignal(&QQuickComboBox::highlighted, index); }

protected:
    QRectF contentRect() const override;
    QSizeF implicitControlSize() const override;
    void geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseUngrabEvent() override;
    void keyPressEvent(QKeyEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;
    void fontChange() override;
    void componentComplete() override;

private:
    void rebuild();
    void textChange();
    void layoutIndicator();
    void setPressed(bool pressed);

    QVariant m_model;
    QList<QVariant> m_entries;
    int m_currentIndex = -1;
    // An index set while the document is still being made, before the model may be: applied at completion.
    int m_pendingIndex = -2;
    int m_highlightedIndex = -1;
    QString m_displayText;
    bool m_hasDisplayText = false;
    QString m_textRole;
    QString m_valueRole;
    bool m_pressed = false;
    int m_down = -1;
    bool m_flat = false;
    QPointer<QQuickItem> m_indicator;
    bool m_ownIndicator = false;
    QQuickPopup *m_popup;
    QPointer<QQuickComboList> m_list;
    bool m_complete = true;
};

// StackView: a stack of pages where only the top one shows.
class QQuickStackView : public QQuickControl {
    Q_OBJECT
    Q_PROPERTY(int depth READ depth NOTIFY depthChanged)
    Q_PROPERTY(bool empty READ isEmpty NOTIFY emptyChanged)
    Q_PROPERTY(bool busy READ isBusy NOTIFY busyChanged)
    Q_PROPERTY(QQuickItem *currentItem READ currentItem NOTIFY currentItemChanged)
    Q_PROPERTY(QVariant initialItem READ initialItem WRITE setInitialItem)

public:
    enum Operation { Transition = -1, Immediate = 0, PushTransition = 1, ReplaceTransition = 2, PopTransition = 3 };
    Q_ENUM(Operation)
    enum LoadBehavior { DontLoad, ForceLoad };
    Q_ENUM(LoadBehavior)

    explicit QQuickStackView(QQuickItem *parent = nullptr);
    ~QQuickStackView() override;

    int depth() const { return static_cast<int>(m_stack.size()); }
    bool isEmpty() const { return m_stack.isEmpty(); }
    bool isBusy() const { return false; }
    QQuickItem *currentItem() const;
    QVariant initialItem() const { return m_initialItem; }
    void setInitialItem(const QVariant &item);

    Q_INVOKABLE QQuickItem *push(const QVariant &item);
    Q_INVOKABLE QQuickItem *push(const QVariant &item, const QVariant &properties);
    Q_INVOKABLE QQuickItem *pop();
    Q_INVOKABLE QQuickItem *pop(const QVariant &item);
    Q_INVOKABLE QQuickItem *replace(const QVariant &item);
    Q_INVOKABLE QQuickItem *replace(const QVariant &item, const QVariant &properties);
    Q_INVOKABLE void clear();
    Q_INVOKABLE QQuickItem *get(int index) const;

signals:
    void depthChanged() { emitSignal(&QQuickStackView::depthChanged); }
    void emptyChanged() { emitSignal(&QQuickStackView::emptyChanged); }
    void busyChanged() { emitSignal(&QQuickStackView::busyChanged); }
    void currentItemChanged() { emitSignal(&QQuickStackView::currentItemChanged); }

protected:
    void componentComplete() override;
    void geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) override;

private:
    struct Entry {
        QPointer<QQuickItem> item;
        QPointer<QObject> originalParent;
        QQuickItem *originalParentItem = nullptr;
        bool owned = false;
    };
    bool makeEntry(const QVariant &item, const QVariant &properties, Entry *entry);
    void release(const Entry &entry);
    void stackChange(int oldDepth, QQuickItem *oldCurrent);
    void layoutItem(QQuickItem *item);

    QList<Entry> m_stack;
    QVariant m_initialItem;
};

// ApplicationWindow: a window with a header, a footer and a content area.
class QQuickApplicationWindow : public QQuickWindowQmlImpl, public QQuickItemChangeListener {
    Q_OBJECT
    Q_PROPERTY(QQuickItem *header READ header WRITE setHeader NOTIFY headerChanged)
    Q_PROPERTY(QQuickItem *footer READ footer WRITE setFooter NOTIFY footerChanged)
    Q_PROPERTY(QQuickItem *menuBar READ menuBar WRITE setMenuBar NOTIFY menuBarChanged)
    Q_PROPERTY(QQuickItem *background READ background WRITE setBackground NOTIFY backgroundChanged)
    Q_PROPERTY(QQuickItem *contentItem READ applicationContentItem CONSTANT)
    Q_PROPERTY(QFont font READ font WRITE setFont NOTIFY fontChanged)
    Q_PROPERTY(QQmlListProperty<QObject> contentData READ contentData)
    Q_CLASSINFO("DefaultProperty", "contentData")

public:
    explicit QQuickApplicationWindow(QWindow *parent = nullptr);
    ~QQuickApplicationWindow() override;

    QQuickItem *header() const { return m_header; }
    void setHeader(QQuickItem *header);
    QQuickItem *footer() const { return m_footer; }
    void setFooter(QQuickItem *footer);
    QQuickItem *menuBar() const { return m_menuBar; }
    void setMenuBar(QQuickItem *menuBar);
    QQuickItem *background() const { return m_background; }
    void setBackground(QQuickItem *background);
    QQuickItem *applicationContentItem() const { return m_content; }
    QFont font() const { return m_font; }
    void setFont(const QFont &font);
    QQmlListProperty<QObject> contentData();

signals:
    void headerChanged() { emitSignal(&QQuickApplicationWindow::headerChanged); }
    void footerChanged() { emitSignal(&QQuickApplicationWindow::footerChanged); }
    void menuBarChanged() { emitSignal(&QQuickApplicationWindow::menuBarChanged); }
    void backgroundChanged() { emitSignal(&QQuickApplicationWindow::backgroundChanged); }
    void fontChanged() { emitSignal(&QQuickApplicationWindow::fontChanged); }

protected:
    void itemGeometryChanged(QQuickItem *item, const QRectF &oldGeometry) override;
    void itemImplicitHeightChanged(QQuickItem *item) override;
    void itemVisibilityChanged(QQuickItem *item) override;

private:
    static void contentDataAppend(QQmlListProperty<QObject> *prop, QObject *object);
    static qsizetype contentDataCount(QQmlListProperty<QObject> *prop);
    static QObject *contentDataAt(QQmlListProperty<QObject> *prop, qsizetype index);
    void setBar(QPointer<QQuickItem> &bar, QQuickItem *item);
    void relayout();

    QPointer<QQuickItem> m_header;
    QPointer<QQuickItem> m_footer;
    QPointer<QQuickItem> m_menuBar;
    QPointer<QQuickItem> m_background;
    QQuickItem *m_content;
    QFont m_font;
};
