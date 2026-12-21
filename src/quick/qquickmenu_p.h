// MIT License - see LICENSE
#pragma once

#include "qquickcontainer_p.h"
#include "qquickpopup_p.h"

class QQuickMenu;
class QQuickMenuBar;
class QQuickMenuList;

// MenuItem: an entry of a Menu.
class QQuickMenuItem : public QQuickAbstractButton {
    Q_OBJECT
    Q_PROPERTY(bool highlighted READ isHighlighted WRITE setHighlighted NOTIFY highlightedChanged)
    Q_PROPERTY(QQuickItem *arrow READ arrow WRITE setArrow NOTIFY arrowChanged)
    Q_PROPERTY(QQuickMenu *menu READ menu NOTIFY menuChanged)
    Q_PROPERTY(QQuickMenu *subMenu READ subMenu NOTIFY subMenuChanged)

public:
    explicit QQuickMenuItem(QQuickItem *parent = nullptr);

    bool isHighlighted() const { return m_highlighted; }
    void setHighlighted(bool highlighted);
    QQuickItem *arrow() const { return m_arrow; }
    void setArrow(QQuickItem *arrow);
    QQuickMenu *menu() const { return m_menu; }
    void setMenu(QQuickMenu *menu);
    QQuickMenu *subMenu() const { return m_subMenu; }
    void setSubMenu(QQuickMenu *menu);

signals:
    void highlightedChanged() { emitSignal(&QQuickMenuItem::highlightedChanged); }
    void arrowChanged() { emitSignal(&QQuickMenuItem::arrowChanged); }
    void menuChanged() { emitSignal(&QQuickMenuItem::menuChanged); }
    void subMenuChanged() { emitSignal(&QQuickMenuItem::subMenuChanged); }
    void triggered() { emitSignal(&QQuickMenuItem::triggered); }

protected:
    void buttonChange() override;
    QColor defaultLabelColor() const override;
    QRectF contentRect() const override;
    QSizeF implicitControlSize() const override;
    void geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) override;
    void hoverEnterEvent(QHoverEvent *event) override;

private:
    void layoutArrow();
    void activate();

    bool m_highlighted = false;
    QPointer<QQuickItem> m_arrow;
    bool m_ownArrow = false;
    QPointer<QQuickMenu> m_menu;
    QPointer<QQuickMenu> m_subMenu;
};

// The column of items a Menu shows.
class QQuickMenuList : public QQuickItem, public QQuickItemChangeListener {
public:
    explicit QQuickMenuList(QQuickItem *parent = nullptr);
    ~QQuickMenuList() override;
    QList<QQuickItem *> items;
    void insert(int index, QQuickItem *item);
    void remove(QQuickItem *item);
    void relayout();

protected:
    void geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) override;
    void itemImplicitWidthChanged(QQuickItem *item) override;
    void itemImplicitHeightChanged(QQuickItem *item) override;
    void itemVisibilityChanged(QQuickItem *item) override;
    void itemDestroyed(QQuickItem *item) override;

private:
    bool m_inLayout = false;
};

// Menu: a popup list of items, actions and sub-menus.
class QQuickMenu : public QQuickPopup {
    Q_OBJECT
    Q_PROPERTY(QString title READ title WRITE setTitle NOTIFY titleChanged)
    Q_PROPERTY(int count READ count NOTIFY countChanged)
    Q_PROPERTY(int currentIndex READ currentIndex WRITE setCurrentIndex NOTIFY currentIndexChanged)
    Q_PROPERTY(bool cascade READ cascade WRITE setCascade RESET resetCascade NOTIFY cascadeChanged)
    Q_PROPERTY(qreal overlap READ overlap WRITE setOverlap NOTIFY overlapChanged)
    Q_PROPERTY(QQuickMenu *parentMenu READ parentMenu NOTIFY parentMenuChanged)
    Q_PROPERTY(QQmlListProperty<QObject> contentData READ menuContentData)
    Q_CLASSINFO("DefaultProperty", "contentData")

public:
    explicit QQuickMenu(QObject *parent = nullptr);
    ~QQuickMenu() override;

    QString title() const { return m_title; }
    void setTitle(const QString &title);
    int count() const;
    int currentIndex() const { return m_currentIndex; }
    void setCurrentIndex(int index);
    bool cascade() const { return m_cascade; }
    void setCascade(bool cascade);
    void resetCascade();
    qreal overlap() const { return m_overlap; }
    void setOverlap(qreal overlap);
    QQuickMenu *parentMenu() const { return m_parentMenu; }
    void setParentMenu(QQuickMenu *menu);
    QQmlListProperty<QObject> menuContentData();

    Q_INVOKABLE QQuickItem *itemAt(int index) const;
    Q_INVOKABLE void addItem(QQuickItem *item);
    Q_INVOKABLE void insertItem(int index, QQuickItem *item);
    Q_INVOKABLE void moveItem(int from, int to);
    Q_INVOKABLE void removeItem(QQuickItem *item);
    Q_INVOKABLE QQuickItem *takeItem(int index);

    Q_INVOKABLE QQuickAction *actionAt(int index) const;
    Q_INVOKABLE void addAction(QQuickAction *action);
    Q_INVOKABLE void insertAction(int index, QQuickAction *action);
    Q_INVOKABLE void removeAction(QQuickAction *action);
    Q_INVOKABLE QQuickAction *takeAction(int index);

    Q_INVOKABLE QQuickMenu *menuAt(int index) const;
    Q_INVOKABLE void addMenu(QQuickMenu *menu);
    Q_INVOKABLE void insertMenu(int index, QQuickMenu *menu);
    Q_INVOKABLE void removeMenu(QQuickMenu *menu);
    Q_INVOKABLE QQuickMenu *takeMenu(int index);

    // popup(), popup(x, y), popup(item), popup(item, x, y) and the forms with a point.
    Q_INVOKABLE void popup(const QVariant &a = QVariant(), const QVariant &b = QVariant(),
                           const QVariant &c = QVariant());
    // Closes the menu and the menus it was opened from.
    Q_INVOKABLE void dismiss();

    // Opens \a item's sub-menu beside it.
    void openSubMenu(QQuickMenuItem *item, bool focus);
    void closeByPolicy() override;
    bool eventFilter(QObject *watched, QEvent *event) override;

signals:
    void titleChanged() { emitSignal(&QQuickMenu::titleChanged); }
    void countChanged() { emitSignal(&QQuickMenu::countChanged); }
    void currentIndexChanged() { emitSignal(&QQuickMenu::currentIndexChanged); }
    void cascadeChanged() { emitSignal(&QQuickMenu::cascadeChanged); }
    void overlapChanged() { emitSignal(&QQuickMenu::overlapChanged); }
    void parentMenuChanged() { emitSignal(&QQuickMenu::parentMenuChanged); }

private:
    static void dataAppend(QQmlListProperty<QObject> *prop, QObject *object);
    static qsizetype dataCount(QQmlListProperty<QObject> *prop);
    static QObject *dataAt(QQmlListProperty<QObject> *prop, qsizetype index);
    void itemInserted(QQuickItem *item);
    void closeSubMenus();
    void moveCurrent(int step);

    QString m_title;
    QQuickMenuList *m_list;
    QList<QPointer<QObject>> m_data;
    int m_currentIndex = -1;
    bool m_cascade = true;
    qreal m_overlap = 0;
    QPointer<QQuickMenu> m_parentMenu;
};

// MenuBarItem: a title in a MenuBar that opens its menu.
class QQuickMenuBarItem : public QQuickAbstractButton {
    Q_OBJECT
    Q_PROPERTY(QQuickMenuBar *menuBar READ menuBar NOTIFY menuBarChanged)
    Q_PROPERTY(QQuickMenu *menu READ menu WRITE setMenu NOTIFY menuChanged)
    Q_PROPERTY(bool highlighted READ isHighlighted WRITE setHighlighted NOTIFY highlightedChanged)

public:
    explicit QQuickMenuBarItem(QQuickItem *parent = nullptr);

    QQuickMenuBar *menuBar() const { return m_menuBar; }
    void setMenuBar(QQuickMenuBar *bar);
    QQuickMenu *menu() const { return m_menu; }
    void setMenu(QQuickMenu *menu);
    bool isHighlighted() const { return m_highlighted; }
    void setHighlighted(bool highlighted);

signals:
    void menuBarChanged() { emitSignal(&QQuickMenuBarItem::menuBarChanged); }
    void menuChanged() { emitSignal(&QQuickMenuBarItem::menuChanged); }
    void highlightedChanged() { emitSignal(&QQuickMenuBarItem::highlightedChanged); }
    void triggered() { emitSignal(&QQuickMenuBarItem::triggered); }

protected:
    void buttonChange() override;
    void hoverEnterEvent(QHoverEvent *event) override;

private:
    QPointer<QQuickMenuBar> m_menuBar;
    QPointer<QQuickMenu> m_menu;
    bool m_highlighted = false;
};

// MenuBar: a row of menus at the top of a window.
class QQuickMenuBar : public QQuickContainer {
    Q_OBJECT
    Q_PROPERTY(QQmlListProperty<QQuickMenu> menus READ menus NOTIFY menusChanged)
    Q_PROPERTY(QQmlListProperty<QObject> contentData READ barContentData)
    Q_CLASSINFO("DefaultProperty", "contentData")

public:
    explicit QQuickMenuBar(QQuickItem *parent = nullptr);

    QQmlListProperty<QQuickMenu> menus();
    QQmlListProperty<QObject> barContentData();

    Q_INVOKABLE QQuickMenu *menuAt(int index) const;
    Q_INVOKABLE void addMenu(QQuickMenu *menu);
    Q_INVOKABLE void insertMenu(int index, QQuickMenu *menu);
    Q_INVOKABLE void removeMenu(QQuickMenu *menu);
    Q_INVOKABLE QQuickMenu *takeMenu(int index);

    // Opens the menu of \a item, closing any other.
    void openMenuOf(QQuickMenuBarItem *item);
    static void placeMenu(QQuickMenuBarItem *item);
    // The menu that is open, if any.
    QQuickMenu *openMenu() const { return m_openMenu; }

signals:
    void menusChanged() { emitSignal(&QQuickMenuBar::menusChanged); }

protected:
    void itemAdded(int index, QQuickItem *item) override;
    void itemRemoved(int index, QQuickItem *item) override;
    void layoutItems() override;
    QSizeF implicitItemsSize() const override;

private:
    static void menusAppend(QQmlListProperty<QQuickMenu> *prop, QQuickMenu *menu);
    static qsizetype menusCount(QQmlListProperty<QQuickMenu> *prop);
    static QQuickMenu *menusAt(QQmlListProperty<QQuickMenu> *prop, qsizetype index);
    static void menusClear(QQmlListProperty<QQuickMenu> *prop);
    static void dataAppend(QQmlListProperty<QObject> *prop, QObject *object);
    static qsizetype dataCount(QQmlListProperty<QObject> *prop);
    static QObject *dataAt(QQmlListProperty<QObject> *prop, qsizetype index);

    QPointer<QQuickMenu> m_openMenu;
};

class QQuickToolTip;

// The ToolTip attached object: a tool tip for any item, shown in a tool tip shared by the engine.
class QQuickToolTipAttached : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString text READ text WRITE setText NOTIFY textChanged)
    Q_PROPERTY(int delay READ delay WRITE setDelay NOTIFY delayChanged)
    Q_PROPERTY(int timeout READ timeout WRITE setTimeout NOTIFY timeoutChanged)
    Q_PROPERTY(bool visible READ isVisible WRITE setVisible NOTIFY visibleChanged)
    Q_PROPERTY(QQuickToolTip *toolTip READ toolTip CONSTANT)

public:
    explicit QQuickToolTipAttached(QObject *parent = nullptr);

    QString text() const { return m_text; }
    void setText(const QString &text);
    int delay() const { return m_delay; }
    void setDelay(int delay);
    int timeout() const { return m_timeout; }
    void setTimeout(int timeout);
    bool isVisible() const { return m_visible; }
    void setVisible(bool visible);
    QQuickToolTip *toolTip() const;

    Q_INVOKABLE void show(const QString &text, int ms = -1);
    Q_INVOKABLE void hide();

signals:
    void textChanged() { emitSignal(&QQuickToolTipAttached::textChanged); }
    void delayChanged() { emitSignal(&QQuickToolTipAttached::delayChanged); }
    void timeoutChanged() { emitSignal(&QQuickToolTipAttached::timeoutChanged); }
    void visibleChanged() { emitSignal(&QQuickToolTipAttached::visibleChanged); }

private:
    void showNow();
    QString m_text;
    int m_delay = 0;
    int m_timeout = -1;
    bool m_visible = false;
    QTimer m_delayTimer;
};

// ToolTip: a short text shown near an item.
class QQuickToolTip : public QQuickPopup {
    Q_OBJECT
    Q_PROPERTY(QString text READ text WRITE setText NOTIFY textChanged)
    Q_PROPERTY(int delay READ delay WRITE setDelay NOTIFY delayChanged)
    Q_PROPERTY(int timeout READ timeout WRITE setTimeout NOTIFY timeoutChanged)

public:
    explicit QQuickToolTip(QObject *parent = nullptr);

    static QQuickToolTipAttached *qmlAttachedProperties(QObject *object);
    // The tool tip that the attached tool tips of \a item share.
    static QQuickToolTip *shared(QQuickItem *item);

    QString text() const { return m_text; }
    void setText(const QString &text);
    int delay() const { return m_delay; }
    void setDelay(int delay);
    int timeout() const { return m_timeout; }
    void setTimeout(int timeout);

    Q_INVOKABLE void show(const QString &text, int ms = -1);
    Q_INVOKABLE void hide();

    // Places the tool tip above its parent, centred, unless x and y were set.
    void placeAbove();

signals:
    void textChanged() { emitSignal(&QQuickToolTip::textChanged); }
    void delayChanged() { emitSignal(&QQuickToolTip::delayChanged); }
    void timeoutChanged() { emitSignal(&QQuickToolTip::timeoutChanged); }

private:
    QString m_text;
    int m_delay = 0;
    int m_timeout = -1;
    QPointer<QQuickLabel> m_label;
    QTimer m_timeoutTimer;
    QTimer m_delayTimer;
};

class QQuickDrawer;

// The strip along a window's edge from which a drawer is dragged open.
class QQuickDrawerEdge : public QQuickItem {
public:
    explicit QQuickDrawerEdge(QQuickDrawer *drawer, QQuickItem *parent);
    void place();
    bool isDragging() const { return m_dragging; }

protected:
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseUngrabEvent() override;

private:
    QQuickDrawer *m_drawer;
    QPointF m_pressPos;
    bool m_dragging = false;
};

// Drawer: a panel that slides in from an edge of the window.
class QQuickDrawer : public QQuickPopup {
    Q_OBJECT
    Q_PROPERTY(Qt::Edge edge READ edge WRITE setEdge NOTIFY edgeChanged)
    Q_PROPERTY(qreal position READ position WRITE setPosition NOTIFY positionChanged)
    Q_PROPERTY(qreal dragMargin READ dragMargin WRITE setDragMargin RESET resetDragMargin NOTIFY dragMarginChanged)
    Q_PROPERTY(bool interactive READ isInteractive WRITE setInteractive NOTIFY interactiveChanged)

public:
    explicit QQuickDrawer(QObject *parent = nullptr);
    ~QQuickDrawer() override;

    Qt::Edge edge() const { return m_edge; }
    void setEdge(Qt::Edge edge);
    qreal position() const { return m_position; }
    void setPosition(qreal position);
    qreal dragMargin() const { return m_dragMargin; }
    void setDragMargin(qreal margin);
    void resetDragMargin();
    bool isInteractive() const { return m_interactive; }
    void setInteractive(bool interactive);

    void reposition() override;
    void componentComplete() override;
    // The length of the drawer across its edge: its width for the left and right edges.
    qreal extent() const;
    // The window item the drawer slides over.
    QQuickItem *windowItem() const;

signals:
    void edgeChanged() { emitSignal(&QQuickDrawer::edgeChanged); }
    void positionChanged() { emitSignal(&QQuickDrawer::positionChanged); }
    void dragMarginChanged() { emitSignal(&QQuickDrawer::dragMarginChanged); }
    void interactiveChanged() { emitSignal(&QQuickDrawer::interactiveChanged); }

private:
    void makeEdge();
    QQuickItem *anchorItem() const;

    Qt::Edge m_edge = Qt::LeftEdge;
    qreal m_position = 0;
    qreal m_dragMargin = -1;
    bool m_interactive = true;
    bool m_placing = false;
    QPointer<QQuickDrawerEdge> m_edgeItem;
    QMetaObject::Connection m_windowConnection;
};
