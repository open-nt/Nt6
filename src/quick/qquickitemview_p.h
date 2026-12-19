// MIT License - see LICENSE
#pragma once

#include <QtCore/qmap.h>
#include <QtCore/qpointer.h>
#include <QtCore/qvariant.h>
#include <QtQml/qqmlcomponent.h>
#include <QtQml/qqmlcontext.h>

#include "qqmlmodels_p.h"
#include "qquickflickable_p.h"

class QAbstractItemModel;
class QVariantAnimation;

// ListView.view, ListView.isCurrentItem and the same for GridView: attached to each delegate the view makes.
class QQuickItemViewAttached : public QObject {
    Q_OBJECT
    Q_PROPERTY(QQuickItem *view READ view NOTIFY viewChanged)
    Q_PROPERTY(bool isCurrentItem READ isCurrentItem NOTIFY isCurrentItemChanged)
    Q_PROPERTY(bool delayRemove READ delayRemove WRITE setDelayRemove NOTIFY delayRemoveChanged)

public:
    explicit QQuickItemViewAttached(QObject *parent);

    QQuickItem *view() const { return m_view; }
    void setView(QQuickItem *view);
    bool isCurrentItem() const { return m_isCurrentItem; }
    void setIsCurrentItem(bool current);
    bool delayRemove() const { return m_delayRemove; }
    void setDelayRemove(bool delay);

signals:
    void viewChanged() { emitSignal(&QQuickItemViewAttached::viewChanged); }
    void isCurrentItemChanged() { emitSignal(&QQuickItemViewAttached::isCurrentItemChanged); }
    void delayRemoveChanged() { emitSignal(&QQuickItemViewAttached::delayRemoveChanged); }

private:
    QPointer<QQuickItem> m_view;
    bool m_isCurrentItem = false;
    bool m_delayRemove = false;
};

// What ListView and GridView share: a model whose entries become items made from a delegate, only for the
// entries in or near the visible part, a current item with an optional highlight under it, a header and a footer.
class QQuickItemView : public QQuickFlickable {
    Q_OBJECT
    Q_PROPERTY(QVariant model READ model WRITE setModel NOTIFY modelChanged)
    Q_PROPERTY(QQmlComponent *delegate READ delegate WRITE setDelegate NOTIFY delegateChanged)
    Q_PROPERTY(int count READ count NOTIFY countChanged)
    Q_PROPERTY(int currentIndex READ currentIndex WRITE setCurrentIndex NOTIFY currentIndexChanged)
    Q_PROPERTY(QQuickItem *currentItem READ currentItem NOTIFY currentItemChanged)
    Q_PROPERTY(bool keyNavigationWraps READ isWrapEnabled WRITE setWrapEnabled NOTIFY keyNavigationWrapsChanged)
    Q_PROPERTY(bool keyNavigationEnabled READ isKeyNavigationEnabled WRITE setKeyNavigationEnabled NOTIFY
                   keyNavigationEnabledChanged)
    Q_PROPERTY(int cacheBuffer READ cacheBuffer WRITE setCacheBuffer NOTIFY cacheBufferChanged)
    Q_PROPERTY(QQmlComponent *header READ header WRITE setHeader NOTIFY headerChanged)
    Q_PROPERTY(QQuickItem *headerItem READ headerItem NOTIFY headerItemChanged)
    Q_PROPERTY(QQmlComponent *footer READ footer WRITE setFooter NOTIFY footerChanged)
    Q_PROPERTY(QQuickItem *footerItem READ footerItem NOTIFY footerItemChanged)
    Q_PROPERTY(QQmlComponent *highlight READ highlight WRITE setHighlight NOTIFY highlightChanged)
    Q_PROPERTY(QQuickItem *highlightItem READ highlightItem NOTIFY highlightItemChanged)
    Q_PROPERTY(bool highlightFollowsCurrentItem READ highlightFollowsCurrentItem WRITE setHighlightFollowsCurrentItem
                   NOTIFY highlightFollowsCurrentItemChanged)
    Q_PROPERTY(int highlightMoveDuration READ highlightMoveDuration WRITE setHighlightMoveDuration NOTIFY
                   highlightMoveDurationChanged)
    Q_PROPERTY(qreal highlightMoveVelocity READ highlightMoveVelocity WRITE setHighlightMoveVelocity NOTIFY
                   highlightMoveVelocityChanged)

public:
    enum PositionMode { Beginning, Center, End, Visible, Contain, SnapPosition };
    Q_ENUM(PositionMode)

    explicit QQuickItemView(QQuickItem *parent = nullptr);
    ~QQuickItemView() override;

    QVariant model() const { return m_model; }
    void setModel(const QVariant &model);
    QQmlComponent *delegate() const { return m_delegate; }
    void setDelegate(QQmlComponent *delegate);
    int count() const { return m_count; }
    int currentIndex() const { return m_currentIndex; }
    void setCurrentIndex(int index);
    QQuickItem *currentItem() const { return m_currentItem; }
    bool isWrapEnabled() const { return m_wrap; }
    void setWrapEnabled(bool wrap);
    bool isKeyNavigationEnabled() const { return m_keyNavigationSet ? m_keyNavigation : isInteractive(); }
    void setKeyNavigationEnabled(bool enabled);
    int cacheBuffer() const { return m_cacheBuffer; }
    void setCacheBuffer(int buffer);
    QQmlComponent *header() const { return m_header; }
    void setHeader(QQmlComponent *header);
    QQuickItem *headerItem() const { return m_headerItem; }
    QQmlComponent *footer() const { return m_footer; }
    void setFooter(QQmlComponent *footer);
    QQuickItem *footerItem() const { return m_footerItem; }
    QQmlComponent *highlight() const { return m_highlight; }
    void setHighlight(QQmlComponent *highlight);
    QQuickItem *highlightItem() const { return m_highlightItem; }
    bool highlightFollowsCurrentItem() const { return m_highlightFollows; }
    void setHighlightFollowsCurrentItem(bool follows);
    int highlightMoveDuration() const { return m_highlightMoveDuration; }
    void setHighlightMoveDuration(int duration);
    qreal highlightMoveVelocity() const { return m_highlightMoveVelocity; }
    void setHighlightMoveVelocity(qreal velocity);

    Q_INVOKABLE void positionViewAtIndex(int index, int mode);
    Q_INVOKABLE void positionViewAtBeginning();
    Q_INVOKABLE void positionViewAtEnd();
    Q_INVOKABLE int indexAt(qreal x, qreal y) const;
    Q_INVOKABLE QQuickItem *itemAt(qreal x, qreal y) const;
    Q_INVOKABLE QQuickItem *itemAtIndex(int index) const;
    Q_INVOKABLE void forceLayout();

signals:
    void modelChanged() { emitSignal(&QQuickItemView::modelChanged); }
    void delegateChanged() { emitSignal(&QQuickItemView::delegateChanged); }
    void countChanged() { emitSignal(&QQuickItemView::countChanged); }
    void currentIndexChanged() { emitSignal(&QQuickItemView::currentIndexChanged); }
    void currentItemChanged() { emitSignal(&QQuickItemView::currentItemChanged); }
    void keyNavigationWrapsChanged() { emitSignal(&QQuickItemView::keyNavigationWrapsChanged); }
    void keyNavigationEnabledChanged() { emitSignal(&QQuickItemView::keyNavigationEnabledChanged); }
    void cacheBufferChanged() { emitSignal(&QQuickItemView::cacheBufferChanged); }
    void headerChanged() { emitSignal(&QQuickItemView::headerChanged); }
    void headerItemChanged() { emitSignal(&QQuickItemView::headerItemChanged); }
    void footerChanged() { emitSignal(&QQuickItemView::footerChanged); }
    void footerItemChanged() { emitSignal(&QQuickItemView::footerItemChanged); }
    void highlightChanged() { emitSignal(&QQuickItemView::highlightChanged); }
    void highlightItemChanged() { emitSignal(&QQuickItemView::highlightItemChanged); }
    void highlightFollowsCurrentItemChanged() { emitSignal(&QQuickItemView::highlightFollowsCurrentItemChanged); }
    void highlightMoveDurationChanged() { emitSignal(&QQuickItemView::highlightMoveDurationChanged); }
    void highlightMoveVelocityChanged() { emitSignal(&QQuickItemView::highlightMoveVelocityChanged); }

protected:
    struct FxItem {
        QPointer<QQuickItem> item;
        QPointer<QQmlContext> context;
        int index = -1;
        qreal pos = 0; // along the direction the view scrolls, in the content
        bool owned = true; // false for the items of an ObjectModel, which the view gives back rather than deletes
    };

    void componentComplete() override;
    void viewportMoved() override;
    void geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) override;

    // Makes, places and drops the delegates for the part of the content that is shown, and sets the content's
    // size, the header and the footer.
    virtual void layout() = 0;
    // Makes the item of `index` if it is not there, and returns where it is in the content.
    virtual QRectF ensureItemRect(int index) = 0;
    // The rectangle the highlight takes for the current item, in the content.
    virtual QRectF highlightRect() const = 0;
    // True if the view scrolls vertically.
    virtual bool scrollsVertically() const = 0;
    virtual QQuickItemViewAttached *attachedFor(QObject *object) const = 0;
    // Told that rows were inserted or removed (already in m_items), before the next layout.
    virtual void rowsInserted(int first, int count, int oldCount);
    virtual void rowsRemoved(int first, int count);
    virtual void modelWasReset();

    FxItem *itemFor(int index, bool create);
    void releaseItem(int index);
    void releaseAllItems(bool keepCurrent = false);
    void requestLayout();
    void updateCurrent();
    void updateHighlight(bool immediate);
    // Moves the delegates, the header, the footer and the highlight by `delta` along the direction of scrolling.
    void shiftItemsBy(qreal delta);
    qreal majorSize(const QQuickItem *item) const;
    void setMajorPos(QQuickItem *item, qreal pos) const;
    qreal viewStart() const { return scrollsVertically() ? contentY() : contentX(); }
    qreal viewSize() const { return scrollsVertically() ? height() : width(); }
    void setViewStart(qreal pos);
    qreal minExtent() const { return scrollsVertically() ? minYExtent() : minXExtent(); }
    qreal maxExtent() const { return scrollsVertically() ? maxYExtent() : maxXExtent(); }
    void setContentMajor(qreal origin, qreal size);
    qreal headerSize() const { return m_headerItem ? majorSize(m_headerItem) : 0; }
    qreal footerSize() const { return m_footerItem ? majorSize(m_footerItem) : 0; }
    void moveCurrentBy(int delta, bool wrap);
    // Takes an item out of the view; it is deleted at the next layout or with the view.
    void disposeItem(QQuickItem *item);
    void flushDisposed();
    // True if the view can make its items: it has a delegate, its DelegateModel has one, or the model is an
    // ObjectModel, whose items need none.
    bool hasDelegate() const;

    QMap<int, FxItem *> m_items;
    bool m_inLayout = false;
    bool m_layoutAgain = false;

private:
    int modelCount() const;
    QVariantMap entry(int index) const;
    // Reads the model through the adaptor: the model itself, or that of a DelegateModel; follows its rows.
    void connectItemModel();
    // The view's delegate, or that of its DelegateModel.
    QQmlComponent *effectiveDelegate() const;
    void setEntry(FxItem *fx);
    void refreshCount();
    void onRowsInserted(int first, int last);
    void onRowsRemoved(int first, int last);
    void onReset();
    void onDataChanged(int first, int last);
    QQuickItem *createExtra(QQmlComponent *component);
    void recreateHeader();
    void recreateFooter();
    void recreateHighlight();
    void watchSize(QQuickItem *item);

    QVariant m_model;
    QPointer<QQmlComponent> m_delegate;
    QtQuickPrivate::ModelAdaptor m_adaptor;
    QPointer<QQmlObjectModel> m_objectModel;
    QPointer<QQmlDelegateModel> m_delegateModel;
    QList<QMetaObject::Connection> m_modelConnections;
    QList<QMetaObject::Connection> m_wrapperConnections;
    QPointer<QQmlComponent> m_header;
    QPointer<QQmlComponent> m_footer;
    QPointer<QQmlComponent> m_highlight;
    QPointer<QQuickItem> m_headerItem;
    QPointer<QQuickItem> m_footerItem;
    QPointer<QQuickItem> m_highlightItem;
    QPointer<QQuickItem> m_currentItem;
    QList<QPointer<QQuickItem>> m_disposed;
    QVariantAnimation *m_highlightAnimation = nullptr;
    QPointF m_highlightFrom;
    QPointF m_highlightTo;
    int m_count = 0;
    int m_currentIndex = -1;
    int m_cacheBuffer = 320;
    int m_highlightMoveDuration = -1;
    qreal m_highlightMoveVelocity = 400;
    bool m_currentIndexSet = false;
    bool m_wrap = false;
    bool m_keyNavigation = true;
    bool m_keyNavigationSet = false;
    bool m_highlightFollows = true;
};

// ListView: the entries of a model in a column or a row, each as tall (or wide) as its delegate makes it.
class QQuickListView : public QQuickItemView {
    Q_OBJECT
    Q_PROPERTY(Orientation orientation READ orientation WRITE setOrientation NOTIFY orientationChanged)
    Q_PROPERTY(qreal spacing READ spacing WRITE setSpacing NOTIFY spacingChanged)

public:
    enum Orientation { Horizontal = Qt::Horizontal, Vertical = Qt::Vertical };
    Q_ENUM(Orientation)

    explicit QQuickListView(QQuickItem *parent = nullptr);
    ~QQuickListView() override;

    Orientation orientation() const { return m_orientation; }
    void setOrientation(Orientation orientation);
    qreal spacing() const { return m_spacing; }
    void setSpacing(qreal spacing);

    Q_INVOKABLE void incrementCurrentIndex();
    Q_INVOKABLE void decrementCurrentIndex();

    static QQuickItemViewAttached *qmlAttachedProperties(QObject *object);

signals:
    void orientationChanged() { emitSignal(&QQuickListView::orientationChanged); }
    void spacingChanged() { emitSignal(&QQuickListView::spacingChanged); }

protected:
    void layout() override;
    QRectF ensureItemRect(int index) override;
    QRectF highlightRect() const override;
    bool scrollsVertically() const override { return m_orientation == Vertical; }
    QQuickItemViewAttached *attachedFor(QObject *object) const override;
    void rowsInserted(int first, int count, int oldCount) override;
    void rowsRemoved(int first, int count) override;
    void modelWasReset() override;
    void keyPressEvent(QKeyEvent *event) override;

private:
    qreal averageSize() const;
    void layoutOnce();

    Orientation m_orientation = Vertical;
    qreal m_spacing = 0;
    // The first item of the run of items the view shows, and where it starts: the layout grows from it.
    int m_anchorIndex = -1;
    qreal m_anchorPos = 0;
    int m_firstIndex = -1;
    int m_lastIndex = -1;
    qreal m_sizeSum = 0;
    int m_sizeCount = 0;
};

// GridView: the entries of a model in cells of the same size, in rows that scroll vertically or in columns that
// scroll horizontally.
class QQuickGridView : public QQuickItemView {
    Q_OBJECT
    Q_PROPERTY(qreal cellWidth READ cellWidth WRITE setCellWidth NOTIFY cellWidthChanged)
    Q_PROPERTY(qreal cellHeight READ cellHeight WRITE setCellHeight NOTIFY cellHeightChanged)
    Q_PROPERTY(Flow flow READ flow WRITE setFlow NOTIFY flowChanged)

public:
    enum Flow { FlowLeftToRight, FlowTopToBottom };
    Q_ENUM(Flow)

    explicit QQuickGridView(QQuickItem *parent = nullptr);
    ~QQuickGridView() override;

    qreal cellWidth() const { return m_cellWidth; }
    void setCellWidth(qreal width);
    qreal cellHeight() const { return m_cellHeight; }
    void setCellHeight(qreal height);
    Flow flow() const { return m_flow; }
    void setFlow(Flow flow);

    Q_INVOKABLE void moveCurrentIndexUp();
    Q_INVOKABLE void moveCurrentIndexDown();
    Q_INVOKABLE void moveCurrentIndexLeft();
    Q_INVOKABLE void moveCurrentIndexRight();

    static QQuickItemViewAttached *qmlAttachedProperties(QObject *object);

signals:
    void cellWidthChanged() { emitSignal(&QQuickGridView::cellWidthChanged); }
    void cellHeightChanged() { emitSignal(&QQuickGridView::cellHeightChanged); }
    void flowChanged() { emitSignal(&QQuickGridView::flowChanged); }

protected:
    void layout() override;
    QRectF ensureItemRect(int index) override;
    QRectF highlightRect() const override;
    bool scrollsVertically() const override { return m_flow == FlowLeftToRight; }
    QQuickItemViewAttached *attachedFor(QObject *object) const override;
    void keyPressEvent(QKeyEvent *event) override;

private:
    // Cells across the direction of scrolling: columns when the grid scrolls vertically.
    int cellsPerLine() const;
    qreal lineSize() const { return scrollsVertically() ? m_cellHeight : m_cellWidth; }
    QRectF cellRect(int index) const;

    qreal m_cellWidth = 100;
    qreal m_cellHeight = 100;
    Flow m_flow = FlowLeftToRight;
};
