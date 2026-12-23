// MIT License - see LICENSE
#pragma once

#include <QtCore/qabstractitemmodel.h>
#include <QtCore/qhash.h>
#include <QtCore/qitemselectionmodel.h>
#include <QtCore/qlist.h>
#include <QtCore/qpointer.h>
#include <QtCore/qvariant.h>
#include <QtQml/qjsvalue.h>
#include <QtQml/qqmlcomponent.h>
#include <QtQml/qqmlcontext.h>

#include "qqmlmodels_p.h"
#include "qquickflickable_p.h"

class QQuickTableViewAttached;
class QQuickTableArrayModel;

// TableView: the cells of a model in rows and columns, each made from the delegate, only for the cells in or
// next to the visible part. Column widths and row heights come from the providers, from setColumnWidth() and
// setRowHeight(), or from the largest implicit size of the delegates loaded in them.
class QQuickTableView : public QQuickFlickable {
    Q_OBJECT
    Q_PROPERTY(QVariant model READ model WRITE setModel NOTIFY modelChanged)
    Q_PROPERTY(QQmlComponent *delegate READ delegate WRITE setDelegate NOTIFY delegateChanged)
    Q_PROPERTY(int rows READ rows NOTIFY rowsChanged)
    Q_PROPERTY(int columns READ columns NOTIFY columnsChanged)
    Q_PROPERTY(qreal rowSpacing READ rowSpacing WRITE setRowSpacing NOTIFY rowSpacingChanged)
    Q_PROPERTY(qreal columnSpacing READ columnSpacing WRITE setColumnSpacing NOTIFY columnSpacingChanged)
    Q_PROPERTY(
        QJSValue rowHeightProvider READ rowHeightProvider WRITE setRowHeightProvider NOTIFY rowHeightProviderChanged)
    Q_PROPERTY(QJSValue columnWidthProvider READ columnWidthProvider WRITE setColumnWidthProvider NOTIFY
                   columnWidthProviderChanged)
    Q_PROPERTY(bool reuseItems READ reuseItems WRITE setReuseItems NOTIFY reuseItemsChanged)
    Q_PROPERTY(QQuickTableView *syncView READ syncView WRITE setSyncView NOTIFY syncViewChanged)
    Q_PROPERTY(Qt::Orientations syncDirection READ syncDirection WRITE setSyncDirection NOTIFY syncDirectionChanged)
    Q_PROPERTY(int leftColumn READ leftColumn NOTIFY leftColumnChanged)
    Q_PROPERTY(int rightColumn READ rightColumn NOTIFY rightColumnChanged)
    Q_PROPERTY(int topRow READ topRow NOTIFY topRowChanged)
    Q_PROPERTY(int bottomRow READ bottomRow NOTIFY bottomRowChanged)
    Q_PROPERTY(
        QItemSelectionModel *selectionModel READ selectionModel WRITE setSelectionModel NOTIFY selectionModelChanged)
    Q_PROPERTY(SelectionBehavior selectionBehavior READ selectionBehavior WRITE setSelectionBehavior NOTIFY
                   selectionBehaviorChanged)
    Q_PROPERTY(SelectionMode selectionMode READ selectionMode WRITE setSelectionMode NOTIFY selectionModeChanged)
    Q_PROPERTY(int currentRow READ currentRow NOTIFY currentRowChanged)
    Q_PROPERTY(int currentColumn READ currentColumn NOTIFY currentColumnChanged)
    Q_PROPERTY(bool keyNavigationEnabled READ keyNavigationEnabled WRITE setKeyNavigationEnabled NOTIFY
                   keyNavigationEnabledChanged)
    Q_PROPERTY(bool pointerNavigationEnabled READ pointerNavigationEnabled WRITE setPointerNavigationEnabled NOTIFY
                   pointerNavigationEnabledChanged)
    Q_PROPERTY(bool alternatingRows READ alternatingRows WRITE setAlternatingRows NOTIFY alternatingRowsChanged)
    Q_PROPERTY(bool resizableColumns READ resizableColumns WRITE setResizableColumns NOTIFY resizableColumnsChanged)
    Q_PROPERTY(bool resizableRows READ resizableRows WRITE setResizableRows NOTIFY resizableRowsChanged)
    Q_PROPERTY(bool animate READ animate WRITE setAnimate NOTIFY animateChanged)
    Q_PROPERTY(EditTriggers editTriggers READ editTriggers WRITE setEditTriggers NOTIFY editTriggersChanged)

public:
    enum PositionModeFlag {
        AlignLeft = Qt::AlignLeft,
        AlignRight = Qt::AlignRight,
        AlignHCenter = Qt::AlignHCenter,
        AlignTop = Qt::AlignTop,
        AlignBottom = Qt::AlignBottom,
        AlignVCenter = Qt::AlignVCenter,
        AlignCenter = AlignVCenter | AlignHCenter,
        Visible = 0x01000,
        Contain = 0x02000
    };
    Q_DECLARE_FLAGS(PositionMode, PositionModeFlag)
    Q_FLAG(PositionMode)
    enum SelectionBehavior { SelectionDisabled, SelectCells, SelectRows, SelectColumns };
    Q_ENUM(SelectionBehavior)
    enum SelectionMode { SingleSelection, ContiguousSelection, ExtendedSelection };
    Q_ENUM(SelectionMode)
    enum EditTrigger {
        NoEditTriggers = 0x0,
        SingleTapped = 0x1,
        DoubleTapped = 0x2,
        SelectedTapped = 0x4,
        EditKeyPressed = 0x8,
        AnyKeyPressed = 0x10
    };
    Q_DECLARE_FLAGS(EditTriggers, EditTrigger)
    Q_FLAG(EditTriggers)

    explicit QQuickTableView(QQuickItem *parent = nullptr);
    ~QQuickTableView() override;

    QVariant model() const { return m_model; }
    void setModel(const QVariant &model);
    QQmlComponent *delegate() const { return m_delegate; }
    void setDelegate(QQmlComponent *delegate);
    int rows() const { return m_rows; }
    int columns() const { return m_columns; }
    qreal rowSpacing() const { return m_rowAxis.spacing; }
    void setRowSpacing(qreal spacing);
    qreal columnSpacing() const { return m_columnAxis.spacing; }
    void setColumnSpacing(qreal spacing);
    QJSValue rowHeightProvider() const { return m_rowAxis.provider; }
    void setRowHeightProvider(const QJSValue &provider);
    QJSValue columnWidthProvider() const { return m_columnAxis.provider; }
    void setColumnWidthProvider(const QJSValue &provider);
    bool reuseItems() const { return m_reuseItems; }
    void setReuseItems(bool reuse);
    QQuickTableView *syncView() const { return m_syncView; }
    void setSyncView(QQuickTableView *view);
    Qt::Orientations syncDirection() const { return m_syncDirection; }
    void setSyncDirection(Qt::Orientations direction);
    int leftColumn() const { return m_leftColumn; }
    int rightColumn() const { return m_rightColumn; }
    int topRow() const { return m_topRow; }
    int bottomRow() const { return m_bottomRow; }
    QItemSelectionModel *selectionModel() const { return m_selectionModel; }
    void setSelectionModel(QItemSelectionModel *model);
    SelectionBehavior selectionBehavior() const { return m_selectionBehavior; }
    void setSelectionBehavior(SelectionBehavior behavior);
    SelectionMode selectionMode() const { return m_selectionMode; }
    void setSelectionMode(SelectionMode mode);
    int currentRow() const { return m_currentRow; }
    int currentColumn() const { return m_currentColumn; }
    bool keyNavigationEnabled() const { return m_keyNavigation; }
    void setKeyNavigationEnabled(bool enabled);
    bool pointerNavigationEnabled() const { return m_pointerNavigation; }
    void setPointerNavigationEnabled(bool enabled);
    bool alternatingRows() const { return m_alternatingRows; }
    void setAlternatingRows(bool alternating);
    bool resizableColumns() const { return m_resizableColumns; }
    void setResizableColumns(bool resizable);
    bool resizableRows() const { return m_resizableRows; }
    void setResizableRows(bool resizable);
    bool animate() const { return m_animate; }
    void setAnimate(bool animate);
    EditTriggers editTriggers() const { return m_editTriggers; }
    void setEditTriggers(EditTriggers triggers);

    Q_INVOKABLE void forceLayout();
    Q_INVOKABLE void positionViewAtCell(const QPointF &cell, int mode, const QPointF &offset = QPointF(),
                                        const QRectF &subRect = QRectF());
    Q_INVOKABLE void positionViewAtRow(int row, int mode, qreal offset = 0, const QRectF &subRect = QRectF());
    Q_INVOKABLE void positionViewAtColumn(int column, int mode, qreal offset = 0, const QRectF &subRect = QRectF());
    Q_INVOKABLE void positionViewAtIndex(const QModelIndex &index, int mode, const QPointF &offset = QPointF(),
                                         const QRectF &subRect = QRectF());
    Q_INVOKABLE QQuickItem *itemAtCell(const QPointF &cell) const;
    Q_INVOKABLE QQuickItem *itemAtCell(int column, int row) const;
    Q_INVOKABLE QQuickItem *itemAtIndex(const QModelIndex &index) const;
    Q_INVOKABLE QPoint cellAtPosition(const QPointF &position, bool includeSpacing = false) const;
    Q_INVOKABLE QPoint cellAtPosition(qreal x, qreal y, bool includeSpacing = false) const;
    Q_INVOKABLE QPoint cellAtPos(const QPointF &position, bool includeSpacing = false) const;
    Q_INVOKABLE QPoint cellAtPos(qreal x, qreal y, bool includeSpacing = false) const;
    Q_INVOKABLE QPoint cellAtIndex(const QModelIndex &index) const;
    Q_INVOKABLE virtual QModelIndex index(int row, int column) const;
    Q_INVOKABLE QModelIndex modelIndex(const QPointF &cell) const;
    Q_INVOKABLE virtual int rowAtIndex(const QModelIndex &index) const;
    Q_INVOKABLE virtual int columnAtIndex(const QModelIndex &index) const;
    Q_INVOKABLE bool isColumnLoaded(int column) const;
    Q_INVOKABLE bool isRowLoaded(int row) const;
    Q_INVOKABLE qreal columnWidth(int column) const;
    Q_INVOKABLE qreal rowHeight(int row) const;
    Q_INVOKABLE qreal implicitColumnWidth(int column) const;
    Q_INVOKABLE qreal implicitRowHeight(int row) const;
    Q_INVOKABLE qreal explicitColumnWidth(int column) const;
    Q_INVOKABLE qreal explicitRowHeight(int row) const;
    Q_INVOKABLE void setColumnWidth(int column, qreal size);
    Q_INVOKABLE void setRowHeight(int row, qreal size);
    Q_INVOKABLE void clearColumnWidths();
    Q_INVOKABLE void clearRowHeights();
    Q_INVOKABLE void edit(const QModelIndex &index);
    Q_INVOKABLE void closeEditor();

    static QQuickTableViewAttached *qmlAttachedProperties(QObject *object);

    // The model whose rows and columns the view shows, as resolveViewModel() made it.
    QAbstractItemModel *viewModel() const { return m_viewModel; }

signals:
    void modelChanged() { emitSignal(&QQuickTableView::modelChanged); }
    void delegateChanged() { emitSignal(&QQuickTableView::delegateChanged); }
    void rowsChanged() { emitSignal(&QQuickTableView::rowsChanged); }
    void columnsChanged() { emitSignal(&QQuickTableView::columnsChanged); }
    void rowSpacingChanged() { emitSignal(&QQuickTableView::rowSpacingChanged); }
    void columnSpacingChanged() { emitSignal(&QQuickTableView::columnSpacingChanged); }
    void rowHeightProviderChanged() { emitSignal(&QQuickTableView::rowHeightProviderChanged); }
    void columnWidthProviderChanged() { emitSignal(&QQuickTableView::columnWidthProviderChanged); }
    void reuseItemsChanged() { emitSignal(&QQuickTableView::reuseItemsChanged); }
    void syncViewChanged() { emitSignal(&QQuickTableView::syncViewChanged); }
    void syncDirectionChanged() { emitSignal(&QQuickTableView::syncDirectionChanged); }
    void leftColumnChanged() { emitSignal(&QQuickTableView::leftColumnChanged); }
    void rightColumnChanged() { emitSignal(&QQuickTableView::rightColumnChanged); }
    void topRowChanged() { emitSignal(&QQuickTableView::topRowChanged); }
    void bottomRowChanged() { emitSignal(&QQuickTableView::bottomRowChanged); }
    void selectionModelChanged() { emitSignal(&QQuickTableView::selectionModelChanged); }
    void selectionBehaviorChanged() { emitSignal(&QQuickTableView::selectionBehaviorChanged); }
    void selectionModeChanged() { emitSignal(&QQuickTableView::selectionModeChanged); }
    void currentRowChanged() { emitSignal(&QQuickTableView::currentRowChanged); }
    void currentColumnChanged() { emitSignal(&QQuickTableView::currentColumnChanged); }
    void keyNavigationEnabledChanged() { emitSignal(&QQuickTableView::keyNavigationEnabledChanged); }
    void pointerNavigationEnabledChanged() { emitSignal(&QQuickTableView::pointerNavigationEnabledChanged); }
    void alternatingRowsChanged() { emitSignal(&QQuickTableView::alternatingRowsChanged); }
    void resizableColumnsChanged() { emitSignal(&QQuickTableView::resizableColumnsChanged); }
    void resizableRowsChanged() { emitSignal(&QQuickTableView::resizableRowsChanged); }
    void animateChanged() { emitSignal(&QQuickTableView::animateChanged); }
    void editTriggersChanged() { emitSignal(&QQuickTableView::editTriggersChanged); }
    void layoutChanged() { emitSignal(&QQuickTableView::layoutChanged); }

protected:
    // A loaded cell: the delegate item of (row, column), with its context.
    struct Cell {
        QPointer<QQuickItem> item;
        QPointer<QQmlContext> context;
        QPointer<QQmlComponent> component;
        int row = -1;
        int column = -1;
        QSizeF natural; // the size the delegate asked for when it was made or reused
    };

    void componentComplete() override;
    void viewportMoved() override;
    void geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) override;
    void keyPressEvent(QKeyEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;
    void mouseUngrabEvent() override;
    bool childMouseEventFilter(QQuickItem *item, QEvent *event) override;

    // The model whose rows and columns the view shows, made from the model property: the item model itself, a
    // one-column model over a number, an array or a string list, or, in a TreeView, the flattened tree.
    virtual QAbstractItemModel *resolveViewModel(const QVariant &model);
    // The model that the selection model selects in, and whose indexes index() returns.
    virtual QAbstractItemModel *selectionTargetModel() const;
    // The context properties and required properties of the delegate of (row, column).
    virtual QVariantMap cellEntry(int row, int column) const;
    // A tap on a cell; TreeView toggles a row on a double tap. Returns true if the tap was used.
    virtual bool cellDoubleTapped(const QPoint &cell);
    // Called when the view model was reset, before the cells are made again.
    virtual void viewModelReset() {}

    // Called on each view whose syncView has just laid out, before it lays out too.
    virtual void syncViewLaidOut() {}
    // Makes the view read its model again: the view model, its connections, the cells and the layout.
    void reloadModel();
    // Sets the current cell through the selection model, and the selection as a click or a key would.
    void navigateTo(const QPoint &cell, Qt::KeyboardModifiers modifiers, bool fromPointer);
    void requestLayout();
    // Sets the delegate's attached view: on the TableView attached object, and on the one of a subclass's type.
    virtual void attachTo(QQuickItem *item);
    // Lays out now, if the view is complete.
    void layout();
    bool isEditing() const { return m_editor != nullptr; }

private:
    struct Axis {
        QList<qreal> size; // resolved size of each row or column; -1 while unknown
        QList<qreal> pos;  // where each starts, with estimates for the unknown sizes before it
        QHash<int, qreal> explicitSize;
        QJSValue provider;
        qreal spacing = 0;
        qreal total = 0;
        qreal guess = -1; // the size taken for those not known: the average of the known ones
    };

    static quint64 key(int row, int column) {
        return (static_cast<quint64>(static_cast<quint32>(row)) << 32) | static_cast<quint32>(column);
    }
    Axis &axis(Qt::Orientation o) { return o == Qt::Vertical ? m_rowAxis : m_columnAxis; }
    const Axis &axis(Qt::Orientation o) const { return o == Qt::Vertical ? m_rowAxis : m_columnAxis; }
    int count(Qt::Orientation o) const { return o == Qt::Vertical ? m_rows : m_columns; }
    bool isSynced(Qt::Orientation o) const;
    // The size of row or column `i` for the layout: the sync view's, the resolved size or an estimate.
    qreal effectiveSize(Qt::Orientation o, int i) const;
    qreal effectiveSpacing(Qt::Orientation o) const;
    qreal estimate(Qt::Orientation o) const;
    void computePositions(Qt::Orientation o);
    // The rows or columns from `from` to `to` in the content, without the hidden ones at the ends.
    std::pair<int, int> span(Qt::Orientation o, qreal from, qreal to) const;
    // Asks the provider, or reads the explicit size; returns false if the size depends on the delegates.
    bool resolveWithoutLoading(Qt::Orientation o, int i);
    qreal callProvider(Qt::Orientation o, int i, bool *ok) const;
    void layoutOnce();
    void placeCells();
    void updateVisibleSpan();
    void notifySyncChildren();
    void resetSizes();

    void connectViewModel();
    void onModelReset();
    void onDataChanged(const QModelIndex &topLeft, const QModelIndex &bottomRight);
    void refreshCounts();

    Cell *cellAt(int row, int column) const { return m_cells.value(key(row, column)); }
    Cell *ensureCell(int row, int column);
    // Makes the delegate item of a cell, or takes one from the pool.
    QQuickItem *createDelegateItem(QQmlComponent *component, const QVariantMap &entry, QQmlContext **context);
    void applyEntry(QQuickItem *item, QQmlContext *context, QQmlComponent *component, const QVariantMap &entry);
    void releaseCell(Cell *cell);
    void releaseAllCells();
    void disposeItem(QQuickItem *item);
    void flushDisposed();
    void clearPool();
    // Sets current, selected and editing again on the loaded cells.
    void updateCellStates();
    void updateCurrent();
    void selectionModelChange();
    QItemSelection selectionFor(const QPoint &from, const QPoint &to) const;
    QQuickTableViewAttached *attachedFor(QObject *object) const;
    bool isCellSelected(int row, int column) const;
    bool isCellCurrent(int row, int column) const;
    QPoint currentCell() const { return {m_currentColumn, m_currentRow}; }
    QPoint nextCell(const QPoint &from, int key) const;
    int nextVisible(Qt::Orientation o, int from, int step) const;
    // The row or column whose trailing edge is within reach of `pos` in the content, for a resize; -1 if none.
    int resizeHandleAt(Qt::Orientation o, qreal pos, qreal across) const;
    bool startResize(const QPointF &viewPos);
    void handleTap(const QPointF &viewPos, Qt::KeyboardModifiers modifiers);
    void handleDoubleTap(const QPointF &viewPos);
    void commitEditor();
    void layoutEditor();

    QVariant m_model;
    QPointer<QQmlComponent> m_delegate;
    QPointer<QAbstractItemModel> m_viewModel;
    QQuickTableArrayModel *m_arrayModel = nullptr;
    QList<QMetaObject::Connection> m_modelConnections;
    QHash<quint64, Cell *> m_cells;
    QList<Cell *> m_pool;
    QList<QPointer<QQuickItem>> m_disposed;
    Axis m_rowAxis;
    Axis m_columnAxis;
    int m_rows = 0;
    int m_columns = 0;
    int m_leftColumn = -1;
    int m_rightColumn = -1;
    int m_topRow = -1;
    int m_bottomRow = -1;
    int m_currentRow = -1;
    int m_currentColumn = -1;
    QPointer<QQuickTableView> m_syncView;
    QList<QPointer<QQuickTableView>> m_syncChildren;
    Qt::Orientations m_syncDirection = Qt::Horizontal | Qt::Vertical;
    QPointer<QItemSelectionModel> m_selectionModel;
    QList<QMetaObject::Connection> m_selectionConnections;
    SelectionBehavior m_selectionBehavior = SelectCells;
    SelectionMode m_selectionMode = ExtendedSelection;
    EditTriggers m_editTriggers;
    QPoint m_anchor{-1, -1};
    QPointer<QQuickItem> m_editor;
    QPoint m_editCell{-1, -1};
    // A press that has not moved yet: a tap when it is released.
    bool m_tapCandidate = false;
    QPointF m_pressPos;
    Qt::Orientation m_resizeOrientation = Qt::Horizontal;
    int m_resizeIndex = -1;
    qreal m_resizeStartPos = 0;
    qreal m_resizeStartSize = 0;
    bool m_reuseItems = true;
    bool m_keyNavigation = true;
    bool m_pointerNavigation = true;
    bool m_alternatingRows = false;
    bool m_resizableColumns = false;
    bool m_resizableRows = false;
    bool m_animate = true;
    bool m_inLayout = false;
    bool m_layoutAgain = false;
    bool m_syncingPosition = false;
};

Q_DECLARE_OPERATORS_FOR_FLAGS(QQuickTableView::PositionMode)
Q_DECLARE_OPERATORS_FOR_FLAGS(QQuickTableView::EditTriggers)

// TableView.view and TableView.editDelegate, on each delegate a table makes, and the pooled, reused and commit
// signals.
class QQuickTableViewAttached : public QObject {
    Q_OBJECT
    Q_PROPERTY(QQuickTableView *view READ view NOTIFY viewChanged)
    Q_PROPERTY(QQmlComponent *editDelegate READ editDelegate WRITE setEditDelegate NOTIFY editDelegateChanged)

public:
    explicit QQuickTableViewAttached(QObject *parent);

    QQuickTableView *view() const { return m_view; }
    void setView(QQuickTableView *view);
    QQmlComponent *editDelegate() const { return m_editDelegate; }
    void setEditDelegate(QQmlComponent *component);

signals:
    void viewChanged() { emitSignal(&QQuickTableViewAttached::viewChanged); }
    void editDelegateChanged() { emitSignal(&QQuickTableViewAttached::editDelegateChanged); }
    void pooled() { emitSignal(&QQuickTableViewAttached::pooled); }
    void reused() { emitSignal(&QQuickTableViewAttached::reused); }
    void commit() { emitSignal(&QQuickTableViewAttached::commit); }

private:
    QPointer<QQuickTableView> m_view;
    QPointer<QQmlComponent> m_editDelegate;
};
