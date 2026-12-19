// MIT License - see LICENSE
#pragma once

#include "qquickcontrol_p.h"

class QQuickRepeater;

// Container: a control that holds a list of items, with one current.
class QQuickContainer : public QQuickControl {
    Q_OBJECT
    Q_PROPERTY(int count READ count NOTIFY countChanged)
    Q_PROPERTY(int currentIndex READ currentIndex WRITE setCurrentIndex NOTIFY currentIndexChanged)
    Q_PROPERTY(QQuickItem *currentItem READ currentItem NOTIFY currentItemChanged)
    Q_PROPERTY(
        qreal contentWidth READ contentWidth WRITE setContentWidth RESET resetContentWidth NOTIFY contentWidthChanged)
    Q_PROPERTY(qreal contentHeight READ contentHeight WRITE setContentHeight RESET resetContentHeight NOTIFY
                   contentHeightChanged)
    Q_PROPERTY(QQmlListProperty<QObject> contentData READ contentData)
    Q_PROPERTY(QQmlListProperty<QQuickItem> contentChildren READ contentChildren NOTIFY contentChildrenChanged)
    Q_CLASSINFO("DefaultProperty", "contentData")

public:
    explicit QQuickContainer(QQuickItem *parent = nullptr);
    ~QQuickContainer() override;

    int count() const { return static_cast<int>(m_items.size()); }
    int currentIndex() const { return m_currentIndex; }
    QQuickItem *currentItem() const { return itemAt(m_currentIndex); }
    qreal contentWidth() const;
    void setContentWidth(qreal width);
    void resetContentWidth();
    qreal contentHeight() const;
    void setContentHeight(qreal height);
    void resetContentHeight();
    QQmlListProperty<QObject> contentData();
    QQmlListProperty<QQuickItem> contentChildren();

    Q_INVOKABLE QQuickItem *itemAt(int index) const;
    // The place of \a item in the container, or -1.
    int indexOfItem(QQuickItem *item) const { return static_cast<int>(m_items.indexOf(item)); }
    Q_INVOKABLE void addItem(QQuickItem *item);
    Q_INVOKABLE void insertItem(int index, QQuickItem *item);
    Q_INVOKABLE void moveItem(int from, int to);
    Q_INVOKABLE void removeItem(QQuickItem *item);
    Q_INVOKABLE QQuickItem *takeItem(int index);

    Q_INVOKABLE void setCurrentIndex(int index);
    Q_INVOKABLE void incrementCurrentIndex();
    Q_INVOKABLE void decrementCurrentIndex();

signals:
    void countChanged() { emitSignal(&QQuickContainer::countChanged); }
    void currentIndexChanged() { emitSignal(&QQuickContainer::currentIndexChanged); }
    void currentItemChanged() { emitSignal(&QQuickContainer::currentItemChanged); }
    void contentWidthChanged() { emitSignal(&QQuickContainer::contentWidthChanged); }
    void contentHeightChanged() { emitSignal(&QQuickContainer::contentHeightChanged); }
    void contentChildrenChanged() { emitSignal(&QQuickContainer::contentChildrenChanged); }

protected:
    // The item that the container's items are children of.
    QQuickItem *itemParent() const;
    const QList<QQuickItem *> &items() const { return m_items; }
    // Hooks for the containers built on this one.
    virtual void itemAdded(int index, QQuickItem *item);
    virtual void itemRemoved(int index, QQuickItem *item);
    virtual void layoutItems();
    virtual void currentChange();
    // The size the items ask for, laid out the way the container lays them out.
    virtual QSizeF implicitItemsSize() const;
    void itemsChange();

    QSizeF implicitControlSize() const override;
    void geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) override;
    void componentComplete() override;
    void itemImplicitWidthChanged(QQuickItem *item) override;
    void itemImplicitHeightChanged(QQuickItem *item) override;
    void itemDestroyed(QQuickItem *item) override;
    void itemVisibilityChanged(QQuickItem *item) override;

private:
    static void contentDataAppend(QQmlListProperty<QObject> *prop, QObject *object);
    static qsizetype contentDataCount(QQmlListProperty<QObject> *prop);
    static QObject *contentDataAt(QQmlListProperty<QObject> *prop, qsizetype index);
    static void contentDataClear(QQmlListProperty<QObject> *prop);
    static qsizetype contentChildrenCount(QQmlListProperty<QQuickItem> *prop);
    static QQuickItem *contentChildrenAt(QQmlListProperty<QQuickItem> *prop, qsizetype index);
    void watchRepeater(QQuickRepeater *repeater);
    void release(QQuickItem *item);

    QList<QQuickItem *> m_items;
    QList<QPointer<QObject>> m_data;
    int m_currentIndex = -1;
    qreal m_contentWidth = -1;
    qreal m_contentHeight = -1;
    bool m_updatingCurrent = false;
};

class QQuickSwipeView;

// The SwipeView attached object, on each page of a SwipeView.
class QQuickSwipeViewAttached : public QObject {
    Q_OBJECT
    Q_PROPERTY(int index READ index NOTIFY indexChanged)
    Q_PROPERTY(bool isCurrentItem READ isCurrentItem NOTIFY isCurrentItemChanged)
    Q_PROPERTY(bool isNextItem READ isNextItem NOTIFY isNextItemChanged)
    Q_PROPERTY(bool isPreviousItem READ isPreviousItem NOTIFY isPreviousItemChanged)
    Q_PROPERTY(QQuickSwipeView *view READ view NOTIFY viewChanged)

public:
    explicit QQuickSwipeViewAttached(QObject *parent = nullptr);
    int index() const { return m_index; }
    bool isCurrentItem() const { return m_view && m_index >= 0 && m_index == m_current; }
    bool isNextItem() const { return m_view && m_index >= 0 && m_index == m_current + 1; }
    bool isPreviousItem() const { return m_view && m_index >= 0 && m_index == m_current - 1; }
    QQuickSwipeView *view() const { return m_view; }

    void update(QQuickSwipeView *view, int index, int current);

signals:
    void indexChanged() { emitSignal(&QQuickSwipeViewAttached::indexChanged); }
    void isCurrentItemChanged() { emitSignal(&QQuickSwipeViewAttached::isCurrentItemChanged); }
    void isNextItemChanged() { emitSignal(&QQuickSwipeViewAttached::isNextItemChanged); }
    void isPreviousItemChanged() { emitSignal(&QQuickSwipeViewAttached::isPreviousItemChanged); }
    void viewChanged() { emitSignal(&QQuickSwipeViewAttached::viewChanged); }

private:
    QPointer<QQuickSwipeView> m_view;
    int m_index = -1;
    int m_current = -1;
};

// SwipeView: pages side by side, one shown at a time, changed by swiping.
class QQuickSwipeView : public QQuickContainer {
    Q_OBJECT
    Q_PROPERTY(bool interactive READ isInteractive WRITE setInteractive NOTIFY interactiveChanged)
    Q_PROPERTY(Qt::Orientation orientation READ orientation WRITE setOrientation NOTIFY orientationChanged)
    Q_PROPERTY(bool horizontal READ isHorizontal NOTIFY orientationChanged)
    Q_PROPERTY(bool vertical READ isVertical NOTIFY orientationChanged)

public:
    explicit QQuickSwipeView(QQuickItem *parent = nullptr);

    static QQuickSwipeViewAttached *qmlAttachedProperties(QObject *object);

    bool isInteractive() const { return m_interactive; }
    void setInteractive(bool interactive);
    Qt::Orientation orientation() const { return m_orientation; }
    void setOrientation(Qt::Orientation orientation);
    bool isHorizontal() const { return m_orientation == Qt::Horizontal; }
    bool isVertical() const { return m_orientation == Qt::Vertical; }

signals:
    void interactiveChanged() { emitSignal(&QQuickSwipeView::interactiveChanged); }
    void orientationChanged() { emitSignal(&QQuickSwipeView::orientationChanged); }

protected:
    void itemAdded(int index, QQuickItem *item) override;
    void itemRemoved(int index, QQuickItem *item) override;
    void layoutItems() override;
    void currentChange() override;
    QSizeF implicitItemsSize() const override;
    bool childMouseEventFilter(QQuickItem *item, QEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseUngrabEvent() override;

private:
    void updateAttached();
    // Positions are in the view's own coordinates.
    void press(const QPointF &pos);
    bool move(const QPointF &pos);
    void release(const QPointF &pos);
    qreal along(const QPointF &point) const { return isHorizontal() ? point.x() : point.y(); }

    bool m_interactive = true;
    Qt::Orientation m_orientation = Qt::Horizontal;
    bool m_pressed = false;
    bool m_dragging = false;
    QPointF m_pressPos;
    qreal m_offset = 0;
};

// PageIndicator: a row of dots that shows which of several pages is current.
class QQuickPageIndicator : public QQuickControl {
    Q_OBJECT
    Q_PROPERTY(int count READ count WRITE setCount NOTIFY countChanged)
    Q_PROPERTY(int currentIndex READ currentIndex WRITE setCurrentIndex NOTIFY currentIndexChanged)
    Q_PROPERTY(bool interactive READ isInteractive WRITE setInteractive NOTIFY interactiveChanged)

public:
    explicit QQuickPageIndicator(QQuickItem *parent = nullptr);

    int count() const { return m_count; }
    void setCount(int count);
    int currentIndex() const { return m_currentIndex; }
    void setCurrentIndex(int index);
    bool isInteractive() const { return m_interactive; }
    void setInteractive(bool interactive);

signals:
    void countChanged() { emitSignal(&QQuickPageIndicator::countChanged); }
    void currentIndexChanged() { emitSignal(&QQuickPageIndicator::currentIndexChanged); }
    void interactiveChanged() { emitSignal(&QQuickPageIndicator::interactiveChanged); }

protected:
    QSizeF implicitControlSize() const override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;

private:
    int dotAt(const QPointF &point) const;
    int m_count = 0;
    int m_currentIndex = 0;
    bool m_interactive = false;
};

// The DialogButtonBox attached object: the role of a button in the box.
class QQuickDialogButtonBoxAttached : public QObject {
    Q_OBJECT
    Q_PROPERTY(int buttonRole READ buttonRole WRITE setButtonRole NOTIFY buttonRoleChanged)

public:
    explicit QQuickDialogButtonBoxAttached(QObject *parent = nullptr);
    int buttonRole() const { return m_role; }
    void setButtonRole(int role);

signals:
    void buttonRoleChanged() { emitSignal(&QQuickDialogButtonBoxAttached::buttonRoleChanged); }

private:
    int m_role = 0;
};

// DialogButtonBox: a row of standard buttons and buttons of your own, each with a role.
class QQuickDialogButtonBox : public QQuickContainer {
    Q_OBJECT
    Q_PROPERTY(int standardButtons READ standardButtons WRITE setStandardButtons NOTIFY standardButtonsChanged)
    Q_PROPERTY(Position position READ position WRITE setPosition NOTIFY positionChanged)
    Q_PROPERTY(int alignment READ alignment WRITE setAlignment RESET resetAlignment NOTIFY alignmentChanged)
    Q_PROPERTY(ButtonLayout buttonLayout READ buttonLayout WRITE setButtonLayout NOTIFY buttonLayoutChanged)

public:
    enum Position { Header, Footer };
    Q_ENUM(Position)
    enum ButtonRole {
        InvalidRole = -1,
        AcceptRole,
        RejectRole,
        DestructiveRole,
        ActionRole,
        HelpRole,
        YesRole,
        NoRole,
        ResetRole,
        ApplyRole
    };
    Q_ENUM(ButtonRole)
    enum ButtonLayout { WinLayout, MacLayout, KdeLayout, GnomeLayout, AndroidLayout };
    Q_ENUM(ButtonLayout)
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

    explicit QQuickDialogButtonBox(QQuickItem *parent = nullptr);

    static QQuickDialogButtonBoxAttached *qmlAttachedProperties(QObject *object);

    int standardButtons() const { return m_standardButtons; }
    void setStandardButtons(int buttons);
    Position position() const { return m_position; }
    void setPosition(Position position);
    int alignment() const { return m_alignment; }
    void setAlignment(int alignment);
    void resetAlignment();
    ButtonLayout buttonLayout() const { return m_layout; }
    void setButtonLayout(ButtonLayout layout);

    Q_INVOKABLE QQuickAbstractButton *standardButton(int button) const;

    // The role of \a button: its attached role, or that of its standard button.
    int roleOf(QQuickItem *button) const;

signals:
    void standardButtonsChanged() { emitSignal(&QQuickDialogButtonBox::standardButtonsChanged); }
    void positionChanged() { emitSignal(&QQuickDialogButtonBox::positionChanged); }
    void alignmentChanged() { emitSignal(&QQuickDialogButtonBox::alignmentChanged); }
    void buttonLayoutChanged() { emitSignal(&QQuickDialogButtonBox::buttonLayoutChanged); }
    void accepted() { emitSignal(&QQuickDialogButtonBox::accepted); }
    void rejected() { emitSignal(&QQuickDialogButtonBox::rejected); }
    void applied() { emitSignal(&QQuickDialogButtonBox::applied); }
    void reset() { emitSignal(&QQuickDialogButtonBox::reset); }
    void discarded() { emitSignal(&QQuickDialogButtonBox::discarded); }
    void helpRequested() { emitSignal(&QQuickDialogButtonBox::helpRequested); }
    void clicked(QQuickAbstractButton *button) { emitSignal(&QQuickDialogButtonBox::clicked, button); }

protected:
    void itemAdded(int index, QQuickItem *item) override;
    void itemRemoved(int index, QQuickItem *item) override;
    void layoutItems() override;
    QSizeF implicitItemsSize() const override;

private:
    void buttonClicked(QQuickAbstractButton *button);

    int m_standardButtons = NoButton;
    Position m_position = Footer;
    int m_alignment = 0;
    ButtonLayout m_layout = KdeLayout;
    QMap<int, QPointer<QQuickAbstractButton>> m_standard;
};

// The SplitView attached object: how an item of a SplitView may be sized.
class QQuickSplitViewAttached : public QObject {
    Q_OBJECT
    Q_PROPERTY(
        qreal minimumWidth READ minimumWidth WRITE setMinimumWidth RESET resetMinimumWidth NOTIFY minimumWidthChanged)
    Q_PROPERTY(qreal minimumHeight READ minimumHeight WRITE setMinimumHeight RESET resetMinimumHeight NOTIFY
                   minimumHeightChanged)
    Q_PROPERTY(qreal preferredWidth READ preferredWidth WRITE setPreferredWidth RESET resetPreferredWidth NOTIFY
                   preferredWidthChanged)
    Q_PROPERTY(qreal preferredHeight READ preferredHeight WRITE setPreferredHeight RESET resetPreferredHeight NOTIFY
                   preferredHeightChanged)
    Q_PROPERTY(
        qreal maximumWidth READ maximumWidth WRITE setMaximumWidth RESET resetMaximumWidth NOTIFY maximumWidthChanged)
    Q_PROPERTY(qreal maximumHeight READ maximumHeight WRITE setMaximumHeight RESET resetMaximumHeight NOTIFY
                   maximumHeightChanged)
    Q_PROPERTY(bool fillWidth READ fillWidth WRITE setFillWidth NOTIFY fillWidthChanged)
    Q_PROPERTY(bool fillHeight READ fillHeight WRITE setFillHeight NOTIFY fillHeightChanged)

public:
    explicit QQuickSplitViewAttached(QObject *parent = nullptr);

    qreal minimumWidth() const { return m_minimumWidth; }
    void setMinimumWidth(qreal width);
    void resetMinimumWidth() { setMinimumWidth(-1); }
    qreal minimumHeight() const { return m_minimumHeight; }
    void setMinimumHeight(qreal height);
    void resetMinimumHeight() { setMinimumHeight(-1); }
    qreal preferredWidth() const { return m_preferredWidth; }
    void setPreferredWidth(qreal width);
    void resetPreferredWidth() { setPreferredWidth(-1); }
    qreal preferredHeight() const { return m_preferredHeight; }
    void setPreferredHeight(qreal height);
    void resetPreferredHeight() { setPreferredHeight(-1); }
    qreal maximumWidth() const { return m_maximumWidth; }
    void setMaximumWidth(qreal width);
    void resetMaximumWidth() { setMaximumWidth(-1); }
    qreal maximumHeight() const { return m_maximumHeight; }
    void setMaximumHeight(qreal height);
    void resetMaximumHeight() { setMaximumHeight(-1); }
    bool fillWidth() const { return m_fillWidth; }
    void setFillWidth(bool fill);
    bool fillHeight() const { return m_fillHeight; }
    void setFillHeight(bool fill);

signals:
    void minimumWidthChanged() { emitSignal(&QQuickSplitViewAttached::minimumWidthChanged); }
    void minimumHeightChanged() { emitSignal(&QQuickSplitViewAttached::minimumHeightChanged); }
    void preferredWidthChanged() { emitSignal(&QQuickSplitViewAttached::preferredWidthChanged); }
    void preferredHeightChanged() { emitSignal(&QQuickSplitViewAttached::preferredHeightChanged); }
    void maximumWidthChanged() { emitSignal(&QQuickSplitViewAttached::maximumWidthChanged); }
    void maximumHeightChanged() { emitSignal(&QQuickSplitViewAttached::maximumHeightChanged); }
    void fillWidthChanged() { emitSignal(&QQuickSplitViewAttached::fillWidthChanged); }
    void fillHeightChanged() { emitSignal(&QQuickSplitViewAttached::fillHeightChanged); }

private:
    void changed();
    qreal m_minimumWidth = -1;
    qreal m_minimumHeight = -1;
    qreal m_preferredWidth = -1;
    qreal m_preferredHeight = -1;
    qreal m_maximumWidth = -1;
    qreal m_maximumHeight = -1;
    bool m_fillWidth = false;
    bool m_fillHeight = false;
};

// SplitView: items side by side with handles between them that resize them.
class QQuickSplitView : public QQuickContainer {
    Q_OBJECT
    Q_PROPERTY(Qt::Orientation orientation READ orientation WRITE setOrientation NOTIFY orientationChanged)
    Q_PROPERTY(bool resizing READ isResizing NOTIFY resizingChanged)

public:
    explicit QQuickSplitView(QQuickItem *parent = nullptr);
    ~QQuickSplitView() override;

    static QQuickSplitViewAttached *qmlAttachedProperties(QObject *object);

    Qt::Orientation orientation() const { return m_orientation; }
    void setOrientation(Qt::Orientation orientation);
    bool isResizing() const { return m_resizing; }

    // Lays the items out again; the attached objects call this when they change.
    void relayout();

signals:
    void orientationChanged() { emitSignal(&QQuickSplitView::orientationChanged); }
    void resizingChanged() { emitSignal(&QQuickSplitView::resizingChanged); }

protected:
    void layoutItems() override;
    QSizeF implicitItemsSize() const override;
    void itemAdded(int index, QQuickItem *item) override;
    void itemRemoved(int index, QQuickItem *item) override;
    bool childMouseEventFilter(QQuickItem *item, QEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseUngrabEvent() override;
    void hoverMoveEvent(QHoverEvent *event) override;

private:
    struct Limits {
        qreal minimum = 0;
        qreal preferred = 0;
        qreal maximum = 0;
        bool fill = false;
    };
    Limits limitsOf(QQuickItem *item) const;
    int fillIndex() const;
    int handleAt(const QPointF &point) const;
    void syncHandles();
    void setResizing(bool resizing);

    Qt::Orientation m_orientation = Qt::Horizontal;
    bool m_resizing = false;
    QList<QPointer<QQuickControlVisual>> m_handles;
    QList<qreal> m_handlePositions;
    int m_dragHandle = -1;
    qreal m_dragStart = 0;
    qreal m_dragSize = 0;
    int m_hoveredHandle = -1;
};
