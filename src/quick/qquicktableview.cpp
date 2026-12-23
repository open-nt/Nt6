// MIT License - see LICENSE
#include "qquicktableview_p.h"

#include "qqmlengine_p.h"

#include <QtCore/qcoreapplication.h>
#include <QtCore/qdebug.h>
#include <QtCore/qmetaobject.h>
#include <QtGui/qevent.h>
#include <QtQml/qqml.h>
#include <QtQml/qqmlengine.h>
#include <QtQuick/qquickwindow.h>

#include <algorithm>
#include <cmath>
#include <utility>

namespace {

// The size of a row or column whose delegates ask for none, and the first estimate of one not yet loaded.
constexpr qreal kDefaultColumnWidth = 100;
constexpr qreal kDefaultRowHeight = 30;
// How near the edge between two columns or rows a press starts a resize.
constexpr qreal kResizeMargin = 5;
// Pooled delegates kept for reuse at most, beyond those the view shows.
constexpr int kMaxPool = 256;

// Sets the required properties of a delegate that `entry` has a value for: those declared in QML with
// "required property", and those a C++ delegate declares REQUIRED in Q_PROPERTY.
void setDelegateProperties(QQmlComponent *component, QObject *object, const QVariantMap &entry) {
    if (!component || !object)
        return;
    QtQuickPrivate::setRequiredProperties(component, object, entry);
    QVariantMap values;
    const QMetaObject *mo = object->metaObject();
    for (int i = 0; i < mo->propertyCount(); ++i) {
        const QMetaProperty p = mo->property(i);
        if (!p.isRequired() || !p.isWritable())
            continue;
        const QString name = QString::fromLatin1(p.name());
        if (entry.contains(name))
            values.insert(name, entry.value(name));
    }
    if (!values.isEmpty())
        component->setInitialProperties(object, values);
}

} // namespace

// The model of a table whose model is not a QAbstractItemModel: a number, an array or a string list, as one
// column. Its indexes are those that index() returns and that a selection model selects.
class QQuickTableArrayModel : public QAbstractTableModel {
public:
    static constexpr int ModelDataRole = Qt::UserRole + 1;

    explicit QQuickTableArrayModel(QObject *parent) : QAbstractTableModel(parent) {}

    int rowCount(const QModelIndex &parent = QModelIndex()) const override {
        return parent.isValid() ? 0 : adaptor.count();
    }
    int columnCount(const QModelIndex &parent = QModelIndex()) const override { return parent.isValid() ? 0 : 1; }
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override {
        if (!index.isValid() || (role != Qt::DisplayRole && role != ModelDataRole))
            return {};
        return adaptor.entry(index.row()).value(QStringLiteral("modelData"));
    }
    QHash<int, QByteArray> roleNames() const override {
        return {{Qt::DisplayRole, QByteArrayLiteral("display")}, {ModelDataRole, QByteArrayLiteral("modelData")}};
    }
    void setSource(const QVariant &model) {
        beginResetModel();
        adaptor.setModel(model);
        endResetModel();
    }

    QtQuickPrivate::ModelAdaptor adaptor;
};

// QQuickTableViewAttached

QQuickTableViewAttached::QQuickTableViewAttached(QObject *parent) : QObject(parent) {}

void QQuickTableViewAttached::setView(QQuickTableView *view) {
    if (m_view == view)
        return;
    m_view = view;
    emit viewChanged();
}

void QQuickTableViewAttached::setEditDelegate(QQmlComponent *component) {
    if (m_editDelegate == component)
        return;
    m_editDelegate = component;
    emit editDelegateChanged();
}

// QQuickTableView

QQuickTableView::QQuickTableView(QQuickItem *parent)
    : QQuickFlickable(parent), m_editTriggers(EditTriggers(DoubleTapped) | EditKeyPressed) {
    setFlag(ItemIsFocusScope, true);
    setActiveFocusOnTab(false);
}

QQuickTableView::~QQuickTableView() {
    for (const QMetaObject::Connection &c : std::as_const(m_modelConnections))
        disconnect(c);
    for (const QMetaObject::Connection &c : std::as_const(m_selectionConnections))
        disconnect(c);
    if (m_syncView)
        m_syncView->m_syncChildren.removeAll(this);
    delete m_editor.data();
    flushDisposed();
    const QList<Cell *> cells = m_cells.values();
    m_cells.clear();
    const QList<Cell *> pool = std::exchange(m_pool, {});
    for (Cell *cell : cells + pool) {
        QtQmlPrivate::endObjects(cell->item.data());
        delete cell->item.data();
        delete cell;
    }
}

QQuickTableViewAttached *QQuickTableView::qmlAttachedProperties(QObject *object) {
    return new QQuickTableViewAttached(object);
}

QQuickTableViewAttached *QQuickTableView::attachedFor(QObject *object) const {
    return qobject_cast<QQuickTableViewAttached *>(qmlAttachedPropertiesObject<QQuickTableView>(object, true));
}

void QQuickTableView::attachTo(QQuickItem *item) {
    if (QQuickTableViewAttached *attached = attachedFor(item))
        attached->setView(this);
}

// Properties

void QQuickTableView::setModel(const QVariant &model) {
    QVariant value = model;
    if (value.metaType().id() == QMetaType::QVariant)
        value = *static_cast<const QVariant *>(value.constData());
    if (m_model == value && m_model.metaType() == value.metaType())
        return;
    m_model = value;
    emit modelChanged();
    if (isComponentComplete())
        reloadModel();
}

void QQuickTableView::setDelegate(QQmlComponent *delegate) {
    if (m_delegate == delegate)
        return;
    m_delegate = delegate;
    emit delegateChanged();
    if (!isComponentComplete())
        return;
    closeEditor();
    releaseAllCells();
    clearPool();
    resetSizes();
    layout();
}

void QQuickTableView::setRowSpacing(qreal spacing) {
    if (qFuzzyCompare(m_rowAxis.spacing + 1, spacing + 1))
        return;
    m_rowAxis.spacing = spacing;
    emit rowSpacingChanged();
    requestLayout();
}

void QQuickTableView::setColumnSpacing(qreal spacing) {
    if (qFuzzyCompare(m_columnAxis.spacing + 1, spacing + 1))
        return;
    m_columnAxis.spacing = spacing;
    emit columnSpacingChanged();
    requestLayout();
}

void QQuickTableView::setRowHeightProvider(const QJSValue &provider) {
    m_rowAxis.provider = provider;
    emit rowHeightProviderChanged();
    m_rowAxis.size.fill(-1);
    requestLayout();
}

void QQuickTableView::setColumnWidthProvider(const QJSValue &provider) {
    m_columnAxis.provider = provider;
    emit columnWidthProviderChanged();
    m_columnAxis.size.fill(-1);
    requestLayout();
}

void QQuickTableView::setReuseItems(bool reuse) {
    if (m_reuseItems == reuse)
        return;
    m_reuseItems = reuse;
    if (!reuse)
        clearPool();
    emit reuseItemsChanged();
}

void QQuickTableView::setSyncView(QQuickTableView *view) {
    if (view == this) {
        qWarning() << "TableView: a view cannot be its own syncView";
        return;
    }
    if (m_syncView == view)
        return;
    if (m_syncView)
        m_syncView->m_syncChildren.removeAll(this);
    m_syncView = view;
    if (view)
        view->m_syncChildren.append(this);
    emit syncViewChanged();
    if (!isComponentComplete())
        return;
    if (view) {
        if (m_syncDirection & Qt::Horizontal)
            setContentX(view->contentX());
        if (m_syncDirection & Qt::Vertical)
            setContentY(view->contentY());
    }
    requestLayout();
}

void QQuickTableView::setSyncDirection(Qt::Orientations direction) {
    if (m_syncDirection == direction)
        return;
    m_syncDirection = direction;
    emit syncDirectionChanged();
    requestLayout();
}

void QQuickTableView::setSelectionModel(QItemSelectionModel *model) {
    if (m_selectionModel == model)
        return;
    for (const QMetaObject::Connection &c : std::as_const(m_selectionConnections))
        disconnect(c);
    m_selectionConnections.clear();
    m_selectionModel = model;
    if (model) {
        m_selectionConnections
            << connect(model, &QItemSelectionModel::selectionChanged, this, [this] { updateCellStates(); })
            << connect(model, &QItemSelectionModel::currentChanged, this, [this] { selectionModelChange(); })
            << connect(model, &QItemSelectionModel::modelChanged, this, [this] { selectionModelChange(); })
            << connect(model, &QObject::destroyed, this, [this] { selectionModelChange(); });
        if (isComponentComplete() && !model->model())
            model->setModel(selectionTargetModel());
    }
    emit selectionModelChanged();
    selectionModelChange();
}

void QQuickTableView::selectionModelChange() {
    updateCurrent();
    updateCellStates();
}

void QQuickTableView::setSelectionBehavior(SelectionBehavior behavior) {
    if (m_selectionBehavior == behavior)
        return;
    m_selectionBehavior = behavior;
    emit selectionBehaviorChanged();
}

void QQuickTableView::setSelectionMode(SelectionMode mode) {
    if (m_selectionMode == mode)
        return;
    m_selectionMode = mode;
    emit selectionModeChanged();
}

void QQuickTableView::setKeyNavigationEnabled(bool enabled) {
    if (m_keyNavigation == enabled)
        return;
    m_keyNavigation = enabled;
    emit keyNavigationEnabledChanged();
}

void QQuickTableView::setPointerNavigationEnabled(bool enabled) {
    if (m_pointerNavigation == enabled)
        return;
    m_pointerNavigation = enabled;
    emit pointerNavigationEnabledChanged();
}

void QQuickTableView::setAlternatingRows(bool alternating) {
    if (m_alternatingRows == alternating)
        return;
    m_alternatingRows = alternating;
    emit alternatingRowsChanged();
}

void QQuickTableView::setResizableColumns(bool resizable) {
    if (m_resizableColumns == resizable)
        return;
    m_resizableColumns = resizable;
    emit resizableColumnsChanged();
}

void QQuickTableView::setResizableRows(bool resizable) {
    if (m_resizableRows == resizable)
        return;
    m_resizableRows = resizable;
    emit resizableRowsChanged();
}

void QQuickTableView::setAnimate(bool animate) {
    if (m_animate == animate)
        return;
    m_animate = animate;
    emit animateChanged();
}

void QQuickTableView::setEditTriggers(EditTriggers triggers) {
    if (m_editTriggers == triggers)
        return;
    m_editTriggers = triggers;
    emit editTriggersChanged();
}

// The model

void QQuickTableView::componentComplete() {
    QQuickFlickable::componentComplete();
    if (m_syncView) {
        if (m_syncDirection & Qt::Horizontal)
            setContentX(m_syncView->contentX());
        if (m_syncDirection & Qt::Vertical)
            setContentY(m_syncView->contentY());
    }
    reloadModel();
}

QAbstractItemModel *QQuickTableView::resolveViewModel(const QVariant &model) {
    if (model.metaType().flags() & QMetaType::PointerToQObject) {
        if (auto *im = qobject_cast<QAbstractItemModel *>(model.value<QObject *>()))
            return im;
    }
    if (!model.isValid() || model.isNull()) {
        if (m_arrayModel)
            m_arrayModel->setSource(QVariant());
        return nullptr;
    }
    if (!m_arrayModel)
        m_arrayModel = new QQuickTableArrayModel(this);
    m_arrayModel->setSource(model);
    return m_arrayModel;
}

QAbstractItemModel *QQuickTableView::selectionTargetModel() const { return m_viewModel; }

void QQuickTableView::reloadModel() {
    closeEditor();
    releaseAllCells();
    m_viewModel = resolveViewModel(m_model);
    connectViewModel();
    refreshCounts();
    resetSizes();
    if (m_selectionModel && !m_selectionModel->model())
        m_selectionModel->setModel(selectionTargetModel());
    viewModelReset();
    layout();
    if (isComponentComplete()) {
        setContentX(std::clamp(contentX(), minXExtent(), std::max(minXExtent(), maxXExtent())));
        setContentY(std::clamp(contentY(), minYExtent(), std::max(minYExtent(), maxYExtent())));
        layout();
    }
    selectionModelChange();
}

void QQuickTableView::connectViewModel() {
    for (const QMetaObject::Connection &c : std::as_const(m_modelConnections))
        disconnect(c);
    m_modelConnections.clear();
    QAbstractItemModel *im = m_viewModel;
    if (!im)
        return;
    const auto reset = [this] { onModelReset(); };
    const auto topLevel = [this](const QModelIndex &parent) {
        if (!parent.isValid())
            onModelReset();
    };
    m_modelConnections << connect(im, &QAbstractItemModel::rowsInserted, this, topLevel)
                       << connect(im, &QAbstractItemModel::rowsRemoved, this, topLevel)
                       << connect(im, &QAbstractItemModel::rowsMoved, this, reset)
                       << connect(im, &QAbstractItemModel::columnsInserted, this, topLevel)
                       << connect(im, &QAbstractItemModel::columnsRemoved, this, topLevel)
                       << connect(im, &QAbstractItemModel::columnsMoved, this, reset)
                       << connect(im, &QAbstractItemModel::modelReset, this, reset)
                       << connect(im, &QAbstractItemModel::layoutChanged, this, reset)
                       << connect(im, &QAbstractItemModel::dataChanged, this,
                                  [this](const QModelIndex &topLeft, const QModelIndex &bottomRight) {
                                      onDataChanged(topLeft, bottomRight);
                                  })
                       << connect(im, &QObject::destroyed, this, [this] {
                              m_viewModel = nullptr;
                              onModelReset();
                          });
}

void QQuickTableView::refreshCounts() {
    const int rows = m_viewModel ? m_viewModel->rowCount() : 0;
    const int columns = m_viewModel ? m_viewModel->columnCount() : 0;
    if (rows != m_rows) {
        m_rows = rows;
        emit rowsChanged();
    }
    if (columns != m_columns) {
        m_columns = columns;
        emit columnsChanged();
    }
}

void QQuickTableView::onModelReset() {
    closeEditor();
    releaseAllCells();
    refreshCounts();
    resetSizes();
    viewModelReset();
    if (!isComponentComplete())
        return;
    layout();
    if (!isMoving()) {
        setContentX(std::clamp(contentX(), minXExtent(), std::max(minXExtent(), maxXExtent())));
        setContentY(std::clamp(contentY(), minYExtent(), std::max(minYExtent(), maxYExtent())));
    }
    layout();
    selectionModelChange();
}

void QQuickTableView::onDataChanged(const QModelIndex &topLeft, const QModelIndex &bottomRight) {
    if (topLeft.parent().isValid())
        return;
    for (Cell *cell : std::as_const(m_cells)) {
        if (cell->row < topLeft.row() || cell->row > bottomRight.row() || cell->column < topLeft.column() ||
            cell->column > bottomRight.column())
            continue;
        applyEntry(cell->item, cell->context, cell->component, cellEntry(cell->row, cell->column));
    }
}

QModelIndex QQuickTableView::index(int row, int column) const {
    if (!m_viewModel || row < 0 || column < 0)
        return {};
    return m_viewModel->index(row, column);
}

QModelIndex QQuickTableView::modelIndex(const QPointF &cell) const {
    return index(static_cast<int>(std::lround(cell.y())), static_cast<int>(std::lround(cell.x())));
}

int QQuickTableView::rowAtIndex(const QModelIndex &index) const {
    if (!index.isValid() || index.model() != m_viewModel || index.parent().isValid())
        return -1;
    return index.row();
}

int QQuickTableView::columnAtIndex(const QModelIndex &index) const {
    if (rowAtIndex(index) < 0)
        return -1;
    return index.column();
}

QPoint QQuickTableView::cellAtIndex(const QModelIndex &index) const {
    const int row = rowAtIndex(index);
    const int column = columnAtIndex(index);
    if (row < 0 || column < 0)
        return {-1, -1};
    return {column, row};
}

QVariantMap QQuickTableView::cellEntry(int row, int column) const {
    QVariantMap props;
    QVariantMap model;
    if (m_arrayModel && m_viewModel == m_arrayModel) {
        props = m_arrayModel->adaptor.entry(row);
        model = props.value(QStringLiteral("model")).toMap();
        // The entry is the display role too, as in Qt.
        if (!props.contains(QStringLiteral("display"))) {
            props.insert(QStringLiteral("display"), props.value(QStringLiteral("modelData")));
            model.insert(QStringLiteral("display"), props.value(QStringLiteral("modelData")));
        }
    } else if (m_viewModel) {
        const QModelIndex mi = m_viewModel->index(row, column);
        const QHash<int, QByteArray> roles = m_viewModel->roleNames();
        for (auto it = roles.cbegin(); it != roles.cend(); ++it) {
            const QVariant value = m_viewModel->data(mi, it.key());
            const QString name = QString::fromUtf8(it.value());
            props.insert(name, value);
            model.insert(name, value);
        }
        if (roles.size() == 1)
            props.insert(QStringLiteral("modelData"), m_viewModel->data(mi, roles.cbegin().key()));
    }
    // The index of the cell counted down the columns, one after the other, as Qt does.
    const int flat = row + column * m_rows;
    props.insert(QStringLiteral("index"), flat);
    props.insert(QStringLiteral("row"), row);
    props.insert(QStringLiteral("column"), column);
    model.insert(QStringLiteral("index"), flat);
    model.insert(QStringLiteral("row"), row);
    model.insert(QStringLiteral("column"), column);
    props.insert(QStringLiteral("model"), model);
    props.insert(QStringLiteral("current"), isCellCurrent(row, column));
    props.insert(QStringLiteral("selected"), isCellSelected(row, column));
    props.insert(QStringLiteral("editing"), m_editCell == QPoint(column, row));
    return props;
}

// Sizes

void QQuickTableView::resetSizes() {
    for (Axis *a : {&m_rowAxis, &m_columnAxis}) {
        a->size.fill(-1);
        a->pos.clear();
        a->guess = -1;
    }
}

bool QQuickTableView::isSynced(Qt::Orientation o) const { return m_syncView && (m_syncDirection & o); }

qreal QQuickTableView::estimate(Qt::Orientation o) const {
    return o == Qt::Vertical ? kDefaultRowHeight : kDefaultColumnWidth;
}

qreal QQuickTableView::effectiveSpacing(Qt::Orientation o) const {
    return isSynced(o) ? m_syncView->effectiveSpacing(o) : axis(o).spacing;
}

qreal QQuickTableView::effectiveSize(Qt::Orientation o, int i) const {
    if (isSynced(o) && i < m_syncView->count(o))
        return m_syncView->effectiveSize(o, i);
    const Axis &a = axis(o);
    const qreal s = a.size.value(i, -1);
    if (s >= 0)
        return s;
    return a.guess > 0 ? a.guess : estimate(o);
}

void QQuickTableView::computePositions(Qt::Orientation o) {
    Axis &a = axis(o);
    const int n = count(o);
    a.size.resize(n, -1);
    a.pos.resize(n);
    const qreal spacing = effectiveSpacing(o);
    // The estimate for the unknown sizes is the average of those known, kept in `total` meanwhile.
    qreal known = 0;
    int knownCount = 0;
    for (int i = 0; i < n; ++i) {
        const qreal s = isSynced(o) && i < m_syncView->count(o) ? m_syncView->effectiveSize(o, i) : a.size.at(i);
        if (s > 0) {
            known += s;
            ++knownCount;
        }
    }
    a.guess = knownCount > 0 ? known / knownCount : estimate(o);
    qreal p = 0;
    bool any = false;
    for (int i = 0; i < n; ++i) {
        a.pos[i] = p;
        qreal s = isSynced(o) && i < m_syncView->count(o) ? m_syncView->effectiveSize(o, i) : a.size.at(i);
        if (s < 0)
            s = a.guess;
        if (s > 0) {
            p += s + spacing;
            any = true;
        }
    }
    a.total = any ? p - spacing : 0;
}

std::pair<int, int> QQuickTableView::span(Qt::Orientation o, qreal from, qreal to) const {
    const Axis &a = axis(o);
    const int n = static_cast<int>(a.pos.size());
    if (n == 0 || to <= from)
        return {-1, -1};
    int lo = static_cast<int>(std::upper_bound(a.pos.cbegin(), a.pos.cend(), from) - a.pos.cbegin()) - 1;
    lo = std::max(lo, 0);
    while (lo < n && (effectiveSize(o, lo) <= 0 || a.pos.at(lo) + effectiveSize(o, lo) <= from))
        ++lo;
    int hi = static_cast<int>(std::lower_bound(a.pos.cbegin(), a.pos.cend(), to) - a.pos.cbegin()) - 1;
    while (hi >= 0 && effectiveSize(o, hi) <= 0)
        --hi;
    if (lo >= n || hi < 0 || hi < lo)
        return {-1, -1};
    return {lo, hi};
}

int QQuickTableView::nextVisible(Qt::Orientation o, int from, int step) const {
    const int n = count(o);
    for (int i = from + step; i >= 0 && i < n; i += step)
        if (effectiveSize(o, i) > 0)
            return i;
    return -1;
}

qreal QQuickTableView::callProvider(Qt::Orientation o, int i, bool *ok) const {
    *ok = false;
    QJSValue provider = axis(o).provider;
    if (!provider.isCallable())
        return -1;
    const QJSValue result = provider.call({QJSValue(i)});
    if (result.isError()) {
        qWarning().noquote() << "TableView:" << result.toString();
        return -1;
    }
    if (!result.isNumber())
        return -1;
    const double value = result.toNumber();
    if (std::isnan(value))
        return -1;
    *ok = true;
    return value;
}

bool QQuickTableView::resolveWithoutLoading(Qt::Orientation o, int i) {
    Axis &a = axis(o);
    if (a.provider.isCallable()) {
        bool ok = false;
        const qreal value = callProvider(o, i, &ok);
        if (ok && value >= 0) {
            a.size[i] = value;
            return true;
        }
        return false;
    }
    if (a.explicitSize.contains(i)) {
        a.size[i] = a.explicitSize.value(i);
        return true;
    }
    return false;
}

// Layout

void QQuickTableView::requestLayout() {
    if (!isComponentComplete())
        return;
    if (m_inLayout) {
        m_layoutAgain = true;
        return;
    }
    layout();
}

void QQuickTableView::forceLayout() {
    // Sizes are asked for again, from the providers and from the delegates.
    resetSizes();
    for (Cell *cell : std::as_const(m_cells))
        applyEntry(cell->item, cell->context, cell->component, cellEntry(cell->row, cell->column));
    requestLayout();
}

void QQuickTableView::layout() {
    if (!isComponentComplete())
        return;
    if (m_inLayout) {
        m_layoutAgain = true;
        return;
    }
    flushDisposed();
    m_inLayout = true;
    for (int pass = 0; pass < 4; ++pass) {
        m_layoutAgain = false;
        layoutOnce();
        if (!m_layoutAgain)
            break;
    }
    m_inLayout = false;
    updateVisibleSpan();
    updateCurrent();
    notifySyncChildren();
    emit layoutChanged();
}

void QQuickTableView::notifySyncChildren() {
    const QList<QPointer<QQuickTableView>> children = m_syncChildren;
    for (const QPointer<QQuickTableView> &child : children) {
        if (!child)
            continue;
        child->syncViewLaidOut();
        if (child)
            child->requestLayout();
    }
}

void QQuickTableView::layoutOnce() {
    if (!m_delegate || !m_viewModel || m_rows == 0 || m_columns == 0) {
        releaseAllCells();
        m_rowAxis.pos.clear();
        m_columnAxis.pos.clear();
        m_rowAxis.size.resize(m_rows, -1);
        m_columnAxis.size.resize(m_columns, -1);
        m_rowAxis.total = m_columnAxis.total = 0;
        setContentWidth(0);
        setContentHeight(0);
        return;
    }
    const qreal vx = contentX();
    const qreal vy = contentY();
    std::pair<int, int> rows{-1, -1};
    std::pair<int, int> columns{-1, -1};
    for (int iter = 0; iter < 8; ++iter) {
        computePositions(Qt::Vertical);
        computePositions(Qt::Horizontal);
        rows = span(Qt::Vertical, vy, vy + height());
        columns = span(Qt::Horizontal, vx, vx + width());
        if (rows.first < 0 || columns.first < 0)
            break;
        // A row and a column on each side are loaded too, so that a small move shows them at once.
        for (auto *s : {&rows, &columns}) {
            const Qt::Orientation o = s == &rows ? Qt::Vertical : Qt::Horizontal;
            const int before = nextVisible(o, s->first, -1);
            const int after = nextVisible(o, s->second, 1);
            if (before >= 0)
                s->first = before;
            if (after >= 0)
                s->second = after;
        }
        bool changed = false;
        for (int r = rows.first; r <= rows.second; ++r)
            if (!(isSynced(Qt::Vertical) && r < m_syncView->m_rows) && m_rowAxis.size.at(r) < 0)
                changed = resolveWithoutLoading(Qt::Vertical, r) || changed;
        for (int c = columns.first; c <= columns.second; ++c)
            if (!(isSynced(Qt::Horizontal) && c < m_syncView->m_columns) && m_columnAxis.size.at(c) < 0)
                changed = resolveWithoutLoading(Qt::Horizontal, c) || changed;
        for (int r = rows.first; r <= rows.second; ++r) {
            if (effectiveSize(Qt::Vertical, r) <= 0)
                continue;
            for (int c = columns.first; c <= columns.second; ++c)
                if (effectiveSize(Qt::Horizontal, c) > 0)
                    ensureCell(r, c);
        }
        // The rows and columns whose size depends on their delegates take the largest implicit size.
        for (int r = rows.first; r <= rows.second; ++r) {
            if ((isSynced(Qt::Vertical) && r < m_syncView->m_rows) || m_rowAxis.size.at(r) >= 0)
                continue;
            const qreal size = implicitRowHeight(r);
            m_rowAxis.size[r] = size > 0 ? size : kDefaultRowHeight;
            changed = true;
        }
        for (int c = columns.first; c <= columns.second; ++c) {
            if ((isSynced(Qt::Horizontal) && c < m_syncView->m_columns) || m_columnAxis.size.at(c) >= 0)
                continue;
            const qreal size = implicitColumnWidth(c);
            m_columnAxis.size[c] = size > 0 ? size : kDefaultColumnWidth;
            changed = true;
        }
        if (!changed)
            break;
    }
    computePositions(Qt::Vertical);
    computePositions(Qt::Horizontal);
    // Cells out of the loaded rows and columns, or in hidden ones, go.
    const QList<Cell *> cells = m_cells.values();
    for (Cell *cell : cells) {
        const bool inside = cell->row >= rows.first && cell->row <= rows.second && cell->column >= columns.first &&
                            cell->column <= columns.second;
        if (!inside || effectiveSize(Qt::Vertical, cell->row) <= 0 || effectiveSize(Qt::Horizontal, cell->column) <= 0)
            releaseCell(cell);
    }
    placeCells();
    setContentWidth(m_columnAxis.total);
    setContentHeight(m_rowAxis.total);
}

void QQuickTableView::placeCells() {
    for (Cell *cell : std::as_const(m_cells)) {
        if (!cell->item)
            continue;
        const qreal x = m_columnAxis.pos.value(cell->column);
        const qreal y = m_rowAxis.pos.value(cell->row);
        cell->item->setPosition(QPointF(x, y));
        cell->item->setSize(
            QSizeF(effectiveSize(Qt::Horizontal, cell->column), effectiveSize(Qt::Vertical, cell->row)));
        cell->item->setVisible(true);
    }
    layoutEditor();
}

void QQuickTableView::updateVisibleSpan() {
    std::pair<int, int> rows{-1, -1};
    std::pair<int, int> columns{-1, -1};
    if (!m_cells.isEmpty()) {
        rows = span(Qt::Vertical, contentY(), contentY() + height());
        columns = span(Qt::Horizontal, contentX(), contentX() + width());
    }
    const auto update = [this](int &field, int value, void (QQuickTableView::*signal)()) {
        if (field == value)
            return;
        field = value;
        (this->*signal)();
    };
    update(m_topRow, rows.first, &QQuickTableView::topRowChanged);
    update(m_bottomRow, rows.second, &QQuickTableView::bottomRowChanged);
    update(m_leftColumn, columns.first, &QQuickTableView::leftColumnChanged);
    update(m_rightColumn, columns.second, &QQuickTableView::rightColumnChanged);
}

void QQuickTableView::viewportMoved() {
    if (!m_syncingPosition) {
        m_syncingPosition = true;
        if (m_syncView) {
            if (m_syncDirection & Qt::Horizontal)
                m_syncView->setContentX(contentX());
            if (m_syncDirection & Qt::Vertical)
                m_syncView->setContentY(contentY());
        }
        const QList<QPointer<QQuickTableView>> children = m_syncChildren;
        for (const QPointer<QQuickTableView> &child : children) {
            if (!child)
                continue;
            if (child->m_syncDirection & Qt::Horizontal)
                child->setContentX(contentX());
            if (child->m_syncDirection & Qt::Vertical)
                child->setContentY(contentY());
        }
        m_syncingPosition = false;
    }
    requestLayout();
}

void QQuickTableView::geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) {
    QQuickFlickable::geometryChange(newGeometry, oldGeometry);
    if (newGeometry.size() != oldGeometry.size())
        requestLayout();
}

// Cells

QQuickTableView::Cell *QQuickTableView::ensureCell(int row, int column) {
    if (Cell *cell = cellAt(row, column)) {
        if (cell->item)
            return cell;
        delete m_cells.take(key(row, column));
    }
    const QVariantMap entry = cellEntry(row, column);
    // The component that makes the cell's delegate: the one place that picks it for a cell, so that a delegate
    // that chooses by row, column or role can be resolved here.
    QQmlComponent *component = m_delegate;
    if (!component)
        return nullptr;
    QQmlContext *context = nullptr;
    Cell *pooled = nullptr;
    for (qsizetype i = m_pool.size() - 1; i >= 0; --i) {
        Cell *candidate = m_pool.at(i);
        if (!candidate->item) {
            delete m_pool.takeAt(i);
            continue;
        }
        if (candidate->component == component) {
            pooled = m_pool.takeAt(i);
            break;
        }
    }
    if (pooled) {
        pooled->row = row;
        pooled->column = column;
        applyEntry(pooled->item, pooled->context, component, entry);
        pooled->item->setVisible(true);
        m_cells.insert(key(row, column), pooled);
        if (QQuickTableViewAttached *attached = attachedFor(pooled->item))
            emit attached->reused();
        return pooled;
    }
    QQuickItem *item = createDelegateItem(component, entry, &context);
    if (!item)
        return nullptr;
    auto *cell = new Cell;
    cell->item = item;
    cell->context = context;
    cell->component = component;
    cell->row = row;
    cell->column = column;
    cell->natural = item->size();
    m_cells.insert(key(row, column), cell);
    return cell;
}

QQuickItem *QQuickTableView::createDelegateItem(QQmlComponent *component, const QVariantMap &entry,
                                                QQmlContext **contextOut) {
    QQmlContext *outer = component->creationContext() ? component->creationContext() : qmlContext(this);
    if (!outer)
        return nullptr;
    auto *context = new QQmlContext(outer);
    for (auto it = entry.cbegin(); it != entry.cend(); ++it)
        context->setContextProperty(it.key(), it.value());
    QObject *object = component->beginCreate(context);
    auto *item = qobject_cast<QQuickItem *>(object);
    if (!item) {
        if (object)
            qWarning() << metaObject()->className() << ": the delegate must make an Item";
        else
            qWarning().noquote() << component->errorString();
        delete object;
        delete context;
        return nullptr;
    }
    context->setParent(item);
    setDelegateProperties(component, item, entry);
    attachTo(item);
    item->setParentItem(contentItem());
    component->completeCreate();
    *contextOut = context;
    return item;
}

void QQuickTableView::applyEntry(QQuickItem *item, QQmlContext *context, QQmlComponent *component,
                                 const QVariantMap &entry) {
    if (!item)
        return;
    if (context)
        for (auto it = entry.cbegin(); it != entry.cend(); ++it)
            context->setContextProperty(it.key(), it.value());
    setDelegateProperties(component, item, entry);
}

void QQuickTableView::releaseCell(Cell *cell) {
    m_cells.remove(key(cell->row, cell->column));
    if (m_editCell == QPoint(cell->column, cell->row))
        closeEditor();
    if (m_reuseItems && cell->item && m_pool.size() < kMaxPool) {
        cell->item->setVisible(false);
        m_pool.append(cell);
        if (QQuickTableViewAttached *attached = attachedFor(cell->item))
            emit attached->pooled();
        return;
    }
    disposeItem(cell->item);
    delete cell;
}

void QQuickTableView::releaseAllCells() {
    const QList<Cell *> cells = m_cells.values();
    for (Cell *cell : cells)
        releaseCell(cell);
}

void QQuickTableView::clearPool() {
    const QList<Cell *> pool = std::exchange(m_pool, {});
    for (Cell *cell : pool) {
        disposeItem(cell->item);
        delete cell;
    }
}

void QQuickTableView::disposeItem(QQuickItem *item) {
    if (!item)
        return;
    // Deleted later: the item may be the one whose event or signal made the view change.
    disconnect(item, nullptr, this, nullptr);
    QtQmlPrivate::endObjects(item);
    item->setVisible(false);
    item->setParentItem(nullptr);
    m_disposed.append(item);
}

void QQuickTableView::flushDisposed() {
    const QList<QPointer<QQuickItem>> items = std::exchange(m_disposed, {});
    for (const QPointer<QQuickItem> &item : items)
        if (item)
            item->deleteLater();
}

QQuickItem *QQuickTableView::itemAtCell(const QPointF &cell) const {
    return itemAtCell(static_cast<int>(std::lround(cell.x())), static_cast<int>(std::lround(cell.y())));
}

QQuickItem *QQuickTableView::itemAtCell(int column, int row) const {
    const Cell *cell = cellAt(row, column);
    return cell ? cell->item.data() : nullptr;
}

QQuickItem *QQuickTableView::itemAtIndex(const QModelIndex &index) const {
    return itemAtCell(columnAtIndex(index), rowAtIndex(index));
}

QPoint QQuickTableView::cellAtPosition(const QPointF &position, bool includeSpacing) const {
    for (const Cell *cell : std::as_const(m_cells)) {
        if (!cell->item)
            continue;
        QRectF rect(cell->item->position(), cell->item->size());
        if (includeSpacing) {
            const qreal dx = effectiveSpacing(Qt::Horizontal) / 2;
            const qreal dy = effectiveSpacing(Qt::Vertical) / 2;
            rect.adjust(-dx, -dy, dx, dy);
        }
        if (rect.contains(position))
            return {cell->column, cell->row};
    }
    return {-1, -1};
}

QPoint QQuickTableView::cellAtPosition(qreal x, qreal y, bool includeSpacing) const {
    return cellAtPosition(QPointF(x, y), includeSpacing);
}

QPoint QQuickTableView::cellAtPos(const QPointF &position, bool includeSpacing) const {
    return cellAtPosition(position, includeSpacing);
}

QPoint QQuickTableView::cellAtPos(qreal x, qreal y, bool includeSpacing) const {
    return cellAtPosition(QPointF(x, y), includeSpacing);
}

bool QQuickTableView::isColumnLoaded(int column) const {
    for (const Cell *cell : std::as_const(m_cells))
        if (cell->column == column && cell->item)
            return true;
    return false;
}

bool QQuickTableView::isRowLoaded(int row) const {
    for (const Cell *cell : std::as_const(m_cells))
        if (cell->row == row && cell->item)
            return true;
    return false;
}

qreal QQuickTableView::columnWidth(int column) const {
    return isColumnLoaded(column) ? effectiveSize(Qt::Horizontal, column) : -1;
}

qreal QQuickTableView::rowHeight(int row) const { return isRowLoaded(row) ? effectiveSize(Qt::Vertical, row) : -1; }

qreal QQuickTableView::implicitColumnWidth(int column) const {
    qreal size = -1;
    for (const Cell *cell : std::as_const(m_cells)) {
        if (cell->column != column || !cell->item)
            continue;
        const qreal w = cell->item->implicitWidth() > 0 ? cell->item->implicitWidth() : cell->natural.width();
        size = std::max(size, w);
    }
    return size;
}

qreal QQuickTableView::implicitRowHeight(int row) const {
    qreal size = -1;
    for (const Cell *cell : std::as_const(m_cells)) {
        if (cell->row != row || !cell->item)
            continue;
        const qreal h = cell->item->implicitHeight() > 0 ? cell->item->implicitHeight() : cell->natural.height();
        size = std::max(size, h);
    }
    return size;
}

qreal QQuickTableView::explicitColumnWidth(int column) const {
    if (isSynced(Qt::Horizontal))
        return m_syncView->explicitColumnWidth(column);
    return m_columnAxis.explicitSize.value(column, -1);
}

qreal QQuickTableView::explicitRowHeight(int row) const {
    if (isSynced(Qt::Vertical))
        return m_syncView->explicitRowHeight(row);
    return m_rowAxis.explicitSize.value(row, -1);
}

void QQuickTableView::setColumnWidth(int column, qreal size) {
    if (column < 0)
        return;
    if (isSynced(Qt::Horizontal)) {
        m_syncView->setColumnWidth(column, size);
        return;
    }
    if (size < 0)
        m_columnAxis.explicitSize.remove(column);
    else
        m_columnAxis.explicitSize.insert(column, size);
    if (column < m_columnAxis.size.size())
        m_columnAxis.size[column] = -1;
    requestLayout();
}

void QQuickTableView::setRowHeight(int row, qreal size) {
    if (row < 0)
        return;
    if (isSynced(Qt::Vertical)) {
        m_syncView->setRowHeight(row, size);
        return;
    }
    if (size < 0)
        m_rowAxis.explicitSize.remove(row);
    else
        m_rowAxis.explicitSize.insert(row, size);
    if (row < m_rowAxis.size.size())
        m_rowAxis.size[row] = -1;
    requestLayout();
}

void QQuickTableView::clearColumnWidths() {
    if (isSynced(Qt::Horizontal)) {
        m_syncView->clearColumnWidths();
        return;
    }
    m_columnAxis.explicitSize.clear();
    m_columnAxis.size.fill(-1);
    requestLayout();
}

void QQuickTableView::clearRowHeights() {
    if (isSynced(Qt::Vertical)) {
        m_syncView->clearRowHeights();
        return;
    }
    m_rowAxis.explicitSize.clear();
    m_rowAxis.size.fill(-1);
    requestLayout();
}

// Positioning

void QQuickTableView::positionViewAtCell(const QPointF &cellPoint, int mode, const QPointF &offset,
                                         const QRectF &subRect) {
    const int column = static_cast<int>(std::lround(cellPoint.x()));
    const int row = static_cast<int>(std::lround(cellPoint.y()));
    if (!isComponentComplete() || row < 0 || row >= m_rows || column < 0 || column >= m_columns)
        return;
    cancelFlick();
    layout();
    const int horizontal = mode & (AlignLeft | AlignRight | AlignHCenter);
    const int vertical = mode & (AlignTop | AlignBottom | AlignVCenter);
    const bool fit = mode & (Visible | Contain);
    // Positions are known better once the cell is loaded, so they are worked out again.
    for (int pass = 0; pass < 3; ++pass) {
        QRectF cell(m_columnAxis.pos.value(column), m_rowAxis.pos.value(row), effectiveSize(Qt::Horizontal, column),
                    effectiveSize(Qt::Vertical, row));
        if (subRect.isValid())
            cell = QRectF(cell.topLeft() + subRect.topLeft(), subRect.size());
        const auto target = [&](qreal start, qreal size, qreal viewStart, qreal viewSize, int align, int low, int high,
                                int center, qreal extra) {
            qreal t = viewStart;
            if (align & low)
                t = start + extra;
            else if (align & high)
                t = start + size - viewSize + extra;
            else if (align & center)
                t = start + size / 2 - viewSize / 2 + extra;
            else if (fit) {
                const bool visible = start + size > viewStart && start < viewStart + viewSize;
                const bool contained = start >= viewStart && start + size <= viewStart + viewSize;
                if ((mode & Visible) ? !visible : !contained)
                    t = (start < viewStart || size > viewSize) ? start : start + size - viewSize;
            }
            return t;
        };
        qreal x = contentX();
        qreal y = contentY();
        if (horizontal || fit)
            x = target(cell.x(), cell.width(), contentX(), width(), horizontal, AlignLeft, AlignRight, AlignHCenter,
                       offset.x());
        if (vertical || fit)
            y = target(cell.y(), cell.height(), contentY(), height(), vertical, AlignTop, AlignBottom, AlignVCenter,
                       offset.y());
        x = std::clamp(x, minXExtent(), std::max(minXExtent(), maxXExtent()));
        y = std::clamp(y, minYExtent(), std::max(minYExtent(), maxYExtent()));
        if (qFuzzyCompare(x + 1, contentX() + 1) && qFuzzyCompare(y + 1, contentY() + 1))
            break;
        setContentX(x);
        setContentY(y);
        layout();
    }
}

void QQuickTableView::positionViewAtRow(int row, int mode, qreal offset, const QRectF &subRect) {
    // Only the vertical part of the mode applies: Visible and Contain look at the row alone.
    int vertical = mode & (AlignTop | AlignBottom | AlignVCenter);
    if (!vertical && (mode & (Visible | Contain))) {
        const qreal start = m_rowAxis.pos.value(row);
        const qreal size = effectiveSize(Qt::Vertical, row);
        const bool visible = start + size > contentY() && start < contentY() + height();
        const bool contained = start >= contentY() && start + size <= contentY() + height();
        if ((mode & Visible) ? visible : contained)
            return;
        vertical = (start < contentY() || size > height()) ? AlignTop : AlignBottom;
    }
    const int column = m_leftColumn >= 0 ? m_leftColumn : 0;
    const qreal x = contentX();
    positionViewAtCell(QPointF(column, row), vertical, QPointF(0, offset), subRect);
    setContentX(x);
}

void QQuickTableView::positionViewAtColumn(int column, int mode, qreal offset, const QRectF &subRect) {
    int horizontal = mode & (AlignLeft | AlignRight | AlignHCenter);
    if (!horizontal && (mode & (Visible | Contain))) {
        const qreal start = m_columnAxis.pos.value(column);
        const qreal size = effectiveSize(Qt::Horizontal, column);
        const bool visible = start + size > contentX() && start < contentX() + width();
        const bool contained = start >= contentX() && start + size <= contentX() + width();
        if ((mode & Visible) ? visible : contained)
            return;
        horizontal = (start < contentX() || size > width()) ? AlignLeft : AlignRight;
    }
    const int row = m_topRow >= 0 ? m_topRow : 0;
    const qreal y = contentY();
    positionViewAtCell(QPointF(column, row), horizontal, QPointF(offset, 0), subRect);
    setContentY(y);
}

void QQuickTableView::positionViewAtIndex(const QModelIndex &index, int mode, const QPointF &offset,
                                          const QRectF &subRect) {
    const QPoint cell = cellAtIndex(index);
    if (cell.x() < 0)
        return;
    positionViewAtCell(QPointF(cell), mode, offset, subRect);
}

// Selection and the current cell

bool QQuickTableView::isCellCurrent(int row, int column) const {
    return row >= 0 && row == m_currentRow && column == m_currentColumn;
}

bool QQuickTableView::isCellSelected(int row, int column) const {
    if (!m_selectionModel || !m_selectionModel->model())
        return false;
    const QModelIndex idx = index(row, column);
    return idx.isValid() && idx.model() == m_selectionModel->model() && m_selectionModel->isSelected(idx);
}

void QQuickTableView::updateCurrent() {
    const QModelIndex current = m_selectionModel ? m_selectionModel->currentIndex() : QModelIndex();
    const int row = rowAtIndex(current);
    const int column = row >= 0 ? columnAtIndex(current) : -1;
    const bool rowChanged = row != m_currentRow;
    const bool columnChanged = column != m_currentColumn;
    m_currentRow = row;
    m_currentColumn = column;
    if (rowChanged)
        emit currentRowChanged();
    if (columnChanged)
        emit currentColumnChanged();
    if (m_editor && m_editCell != QPoint(column, row))
        closeEditor();
}

void QQuickTableView::updateCellStates() {
    for (Cell *cell : std::as_const(m_cells)) {
        if (!cell->item)
            continue;
        QVariantMap states;
        states.insert(QStringLiteral("current"), isCellCurrent(cell->row, cell->column));
        states.insert(QStringLiteral("selected"), isCellSelected(cell->row, cell->column));
        states.insert(QStringLiteral("editing"), m_editCell == QPoint(cell->column, cell->row));
        applyEntry(cell->item, cell->context, cell->component, states);
    }
}

QItemSelection QQuickTableView::selectionFor(const QPoint &from, const QPoint &to) const {
    int r0 = std::min(from.y(), to.y());
    int r1 = std::max(from.y(), to.y());
    int c0 = std::min(from.x(), to.x());
    int c1 = std::max(from.x(), to.x());
    if (m_selectionBehavior == SelectRows) {
        c0 = 0;
        c1 = m_columns - 1;
    } else if (m_selectionBehavior == SelectColumns) {
        r0 = 0;
        r1 = m_rows - 1;
    }
    QItemSelection selection;
    // Rows next to each other under the same parent make one range.
    QModelIndex runStart;
    QModelIndex runEnd;
    for (int r = r0; r <= r1; ++r) {
        const QModelIndex first = index(r, c0);
        const QModelIndex last = index(r, c1);
        if (!first.isValid() || !last.isValid())
            continue;
        if (runStart.isValid() && first.parent() == runStart.parent() && first.row() == runEnd.row() + 1) {
            runEnd = last;
            continue;
        }
        if (runStart.isValid())
            selection.select(runStart, runEnd);
        runStart = first;
        runEnd = last;
    }
    if (runStart.isValid())
        selection.select(runStart, runEnd);
    return selection;
}

void QQuickTableView::navigateTo(const QPoint &cell, Qt::KeyboardModifiers modifiers, bool fromPointer) {
    if (!m_selectionModel || cell.x() < 0 || cell.y() < 0)
        return;
    const QModelIndex idx = index(cell.y(), cell.x());
    if (!idx.isValid())
        return;
    if (!m_selectionModel->model())
        m_selectionModel->setModel(selectionTargetModel());
    if (m_selectionBehavior != SelectionDisabled) {
        const bool shift = modifiers & Qt::ShiftModifier;
        const bool control = modifiers & Qt::ControlModifier;
        const bool extendable = m_selectionMode != SingleSelection && m_anchor.x() >= 0 && m_anchor.y() >= 0 &&
                                m_anchor.y() < m_rows && m_anchor.x() < m_columns;
        if (shift && extendable) {
            const bool keep = control && m_selectionMode == ExtendedSelection;
            m_selectionModel->select(selectionFor(m_anchor, cell),
                                     keep ? QItemSelectionModel::Select : QItemSelectionModel::ClearAndSelect);
        } else if (control && fromPointer && m_selectionMode == ExtendedSelection) {
            m_selectionModel->select(selectionFor(cell, cell), QItemSelectionModel::Toggle);
            m_anchor = cell;
        } else if (fromPointer) {
            m_selectionModel->select(selectionFor(cell, cell), QItemSelectionModel::ClearAndSelect);
            m_anchor = cell;
        } else {
            m_selectionModel->clearSelection();
            m_anchor = cell;
        }
    }
    m_selectionModel->setCurrentIndex(idx, QItemSelectionModel::NoUpdate);
}

QPoint QQuickTableView::nextCell(const QPoint &from, int key) const {
    QPoint cell = from;
    const auto firstVisible = [this](Qt::Orientation o) { return nextVisible(o, -1, 1); };
    const auto lastVisible = [this](Qt::Orientation o) { return nextVisible(o, count(o), -1); };
    const auto stepped = [this](Qt::Orientation o, int start, int step) {
        const int next = nextVisible(o, start, step);
        return next >= 0 ? next : start;
    };
    const int page = std::max(1, m_bottomRow - m_topRow);
    switch (key) {
    case Qt::Key_Up:
        cell.setY(stepped(Qt::Vertical, from.y(), -1));
        break;
    case Qt::Key_Down:
        cell.setY(stepped(Qt::Vertical, from.y(), 1));
        break;
    case Qt::Key_Left:
        cell.setX(stepped(Qt::Horizontal, from.x(), -1));
        break;
    case Qt::Key_Right:
        cell.setX(stepped(Qt::Horizontal, from.x(), 1));
        break;
    case Qt::Key_PageUp: {
        int row = std::max(0, from.y() - page);
        if (effectiveSize(Qt::Vertical, row) <= 0)
            row = stepped(Qt::Vertical, row, 1);
        cell.setY(std::min(row, from.y()));
        break;
    }
    case Qt::Key_PageDown: {
        int row = std::min(m_rows - 1, from.y() + page);
        if (effectiveSize(Qt::Vertical, row) <= 0)
            row = stepped(Qt::Vertical, row, -1);
        cell.setY(std::max(row, from.y()));
        break;
    }
    case Qt::Key_Home:
        cell.setX(firstVisible(Qt::Horizontal));
        break;
    case Qt::Key_End:
        cell.setX(lastVisible(Qt::Horizontal));
        break;
    default:
        break;
    }
    return cell;
}

void QQuickTableView::keyPressEvent(QKeyEvent *event) {
    const int key = event->key();
    if (m_editor) {
        if (key == Qt::Key_Escape) {
            closeEditor();
            event->accept();
            return;
        }
        if (key == Qt::Key_Return || key == Qt::Key_Enter) {
            commitEditor();
            event->accept();
            return;
        }
        event->ignore();
        return;
    }
    if (!m_keyNavigation || !m_selectionModel || m_rows == 0 || m_columns == 0) {
        QQuickFlickable::keyPressEvent(event);
        return;
    }
    const QPoint current = currentCell();
    const bool hasCurrent = current.x() >= 0 && current.y() >= 0;
    if ((key == Qt::Key_Return || key == Qt::Key_Enter) && (m_editTriggers & EditKeyPressed) && hasCurrent) {
        edit(index(current.y(), current.x()));
        event->accept();
        return;
    }
    switch (key) {
    case Qt::Key_Up:
    case Qt::Key_Down:
    case Qt::Key_Left:
    case Qt::Key_Right:
    case Qt::Key_PageUp:
    case Qt::Key_PageDown:
    case Qt::Key_Home:
    case Qt::Key_End: {
        QPoint next;
        if (hasCurrent) {
            next = nextCell(current, key);
            if (event->modifiers() & Qt::ControlModifier) {
                if (key == Qt::Key_Home)
                    next.setY(nextVisible(Qt::Vertical, -1, 1));
                else if (key == Qt::Key_End)
                    next.setY(nextVisible(Qt::Vertical, m_rows, -1));
            }
        } else {
            next = QPoint(m_leftColumn >= 0 ? m_leftColumn : nextVisible(Qt::Horizontal, -1, 1),
                          m_topRow >= 0 ? m_topRow : nextVisible(Qt::Vertical, -1, 1));
        }
        navigateTo(next, event->modifiers(), false);
        positionViewAtCell(QPointF(next), Contain);
        event->accept();
        return;
    }
    default:
        break;
    }
    if ((m_editTriggers & AnyKeyPressed) && hasCurrent && !event->text().isEmpty() && event->text().at(0).isPrint()) {
        edit(index(current.y(), current.x()));
        QQuickItem *target = window() ? window()->activeFocusItem() : nullptr;
        if (m_editor && target && target != this) {
            QKeyEvent copy(event->type(), key, event->modifiers(), event->text());
            QCoreApplication::sendEvent(target, &copy);
        }
        event->accept();
        return;
    }
    QQuickFlickable::keyPressEvent(event);
}

// The pointer

int QQuickTableView::resizeHandleAt(Qt::Orientation o, qreal pos, qreal across) const {
    const Qt::Orientation other = o == Qt::Vertical ? Qt::Horizontal : Qt::Vertical;
    if (across < 0 || across > axis(other).total)
        return -1;
    const int first = o == Qt::Vertical ? m_topRow : m_leftColumn;
    const int last = o == Qt::Vertical ? m_bottomRow : m_rightColumn;
    if (first < 0)
        return -1;
    for (int i = first; i <= last; ++i) {
        const qreal size = effectiveSize(o, i);
        if (size <= 0)
            continue;
        const qreal edge = axis(o).pos.value(i) + size;
        if (std::abs(pos - edge) <= kResizeMargin)
            return i;
    }
    return -1;
}

bool QQuickTableView::startResize(const QPointF &viewPos) {
    if (!m_resizableColumns && !m_resizableRows)
        return false;
    const QPointF p = mapToItem(contentItem(), viewPos);
    if (m_resizableColumns) {
        const int column = resizeHandleAt(Qt::Horizontal, p.x(), p.y());
        if (column >= 0) {
            m_resizeOrientation = Qt::Horizontal;
            m_resizeIndex = column;
            m_resizeStartPos = viewPos.x();
            m_resizeStartSize = effectiveSize(Qt::Horizontal, column);
            return true;
        }
    }
    if (m_resizableRows) {
        const int row = resizeHandleAt(Qt::Vertical, p.y(), p.x());
        if (row >= 0) {
            m_resizeOrientation = Qt::Vertical;
            m_resizeIndex = row;
            m_resizeStartPos = viewPos.y();
            m_resizeStartSize = effectiveSize(Qt::Vertical, row);
            return true;
        }
    }
    return false;
}

void QQuickTableView::mousePressEvent(QMouseEvent *event) {
    if (event->button() != Qt::LeftButton) {
        event->ignore();
        return;
    }
    if (startResize(event->position())) {
        cancelFlick();
        event->accept();
        return;
    }
    m_tapCandidate = true;
    m_pressPos = event->position();
    if (isInteractive())
        QQuickFlickable::mousePressEvent(event);
    event->accept();
}

void QQuickTableView::mouseMoveEvent(QMouseEvent *event) {
    if (m_resizeIndex >= 0) {
        const qreal pos = m_resizeOrientation == Qt::Horizontal ? event->position().x() : event->position().y();
        const qreal size = std::max<qreal>(1, m_resizeStartSize + pos - m_resizeStartPos);
        if (m_resizeOrientation == Qt::Horizontal)
            setColumnWidth(m_resizeIndex, size);
        else
            setRowHeight(m_resizeIndex, size);
        event->accept();
        return;
    }
    if (isInteractive())
        QQuickFlickable::mouseMoveEvent(event);
    if (isDragging())
        m_tapCandidate = false;
    event->accept();
}

void QQuickTableView::mouseReleaseEvent(QMouseEvent *event) {
    if (m_resizeIndex >= 0) {
        m_resizeIndex = -1;
        event->accept();
        return;
    }
    const bool wasDragging = isDragging();
    if (isInteractive())
        QQuickFlickable::mouseReleaseEvent(event);
    if (m_tapCandidate && !wasDragging)
        handleTap(event->position(), event->modifiers());
    m_tapCandidate = false;
    event->accept();
}

void QQuickTableView::mouseDoubleClickEvent(QMouseEvent *event) {
    if (event->button() != Qt::LeftButton) {
        event->ignore();
        return;
    }
    handleDoubleTap(event->position());
    event->accept();
}

void QQuickTableView::mouseUngrabEvent() {
    m_resizeIndex = -1;
    m_tapCandidate = false;
    QQuickFlickable::mouseUngrabEvent();
}

bool QQuickTableView::childMouseEventFilter(QQuickItem *item, QEvent *event) {
    // Presses on the editor are its own.
    for (QQuickItem *p = item; p && m_editor; p = p->parentItem())
        if (p == m_editor)
            return false;
    switch (event->type()) {
    case QEvent::MouseButtonPress: {
        auto *mouse = static_cast<QMouseEvent *>(event);
        if (mouse->button() == Qt::LeftButton && startResize(mouse->position())) {
            cancelFlick();
            grabMouse();
            return true;
        }
        m_tapCandidate = mouse->button() == Qt::LeftButton;
        m_pressPos = mouse->position();
        break;
    }
    case QEvent::MouseButtonRelease: {
        auto *mouse = static_cast<QMouseEvent *>(event);
        const bool wasDragging = isDragging();
        const bool filtered = QQuickFlickable::childMouseEventFilter(item, event);
        if (m_tapCandidate && !wasDragging && !filtered)
            handleTap(mouse->position(), mouse->modifiers());
        m_tapCandidate = false;
        return filtered;
    }
    case QEvent::MouseButtonDblClick: {
        auto *mouse = static_cast<QMouseEvent *>(event);
        if (mouse->button() != Qt::LeftButton)
            return false;
        const QPointF p = mapToItem(contentItem(), mouse->position());
        const QPoint cell = cellAtPosition(p, true);
        if (cell.x() < 0)
            return false;
        // The view takes the double click when it does something with it.
        const bool toggles = cellDoubleTapped(cell);
        if (toggles)
            return true;
        if (m_editTriggers & DoubleTapped) {
            edit(index(cell.y(), cell.x()));
            return m_editor != nullptr;
        }
        return false;
    }
    default:
        break;
    }
    const bool filtered = QQuickFlickable::childMouseEventFilter(item, event);
    if (isDragging())
        m_tapCandidate = false;
    return filtered;
}

void QQuickTableView::handleTap(const QPointF &viewPos, Qt::KeyboardModifiers modifiers) {
    const QPointF p = mapToItem(contentItem(), viewPos);
    const QPoint cell = cellAtPosition(p, true);
    if (m_editor && cell != m_editCell)
        closeEditor();
    if (cell.x() < 0)
        return;
    const QModelIndex idx = index(cell.y(), cell.x());
    const bool wasSelectedCurrent = isCellCurrent(cell.y(), cell.x()) && isCellSelected(cell.y(), cell.x());
    if (m_pointerNavigation && m_selectionModel) {
        if (m_keyNavigation)
            forceActiveFocus(Qt::MouseFocusReason);
        if ((m_editTriggers & SelectedTapped) && wasSelectedCurrent && !(modifiers & ~Qt::KeypadModifier)) {
            edit(idx);
            return;
        }
        navigateTo(cell, modifiers, true);
    }
    if (m_editTriggers & SingleTapped)
        edit(idx);
}

void QQuickTableView::handleDoubleTap(const QPointF &viewPos) {
    const QPointF p = mapToItem(contentItem(), viewPos);
    const QPoint cell = cellAtPosition(p, true);
    if (cell.x() < 0)
        return;
    if (cellDoubleTapped(cell))
        return;
    if (m_editTriggers & DoubleTapped)
        edit(index(cell.y(), cell.x()));
}

bool QQuickTableView::cellDoubleTapped(const QPoint &) { return false; }

// Editing

void QQuickTableView::edit(const QModelIndex &idx) {
    const int row = rowAtIndex(idx);
    const int column = columnAtIndex(idx);
    if (row < 0 || column < 0) {
        qWarning() << "TableView::edit(): the index is not a cell of the view";
        return;
    }
    closeEditor();
    if (m_selectionModel) {
        if (!m_selectionModel->model())
            m_selectionModel->setModel(selectionTargetModel());
        m_selectionModel->setCurrentIndex(index(row, column), QItemSelectionModel::NoUpdate);
    }
    positionViewAtCell(QPointF(column, row), Contain);
    Cell *cell = cellAt(row, column);
    if (!cell || !cell->item)
        return;
    QQuickTableViewAttached *attached = attachedFor(cell->item);
    QQmlComponent *component = attached ? attached->editDelegate() : nullptr;
    if (!component)
        return;
    QQmlContext *outer = component->creationContext() ? component->creationContext() : qmlContext(cell->item);
    if (!outer)
        return;
    m_editCell = QPoint(column, row);
    const QVariantMap entry = cellEntry(row, column);
    auto *context = new QQmlContext(outer);
    for (auto it = entry.cbegin(); it != entry.cend(); ++it)
        context->setContextProperty(it.key(), it.value());
    QObject *object = component->beginCreate(context);
    auto *editor = qobject_cast<QQuickItem *>(object);
    if (!editor) {
        if (!object)
            qWarning().noquote() << component->errorString();
        delete object;
        delete context;
        m_editCell = QPoint(-1, -1);
        return;
    }
    context->setParent(editor);
    setDelegateProperties(component, editor, entry);
    attachTo(editor);
    editor->setParent(cell->item);
    editor->setParentItem(cell->item);
    editor->setZ(1);
    component->completeCreate();
    m_editor = editor;
    layoutEditor();
    editor->forceActiveFocus(Qt::OtherFocusReason);
    updateCellStates();
}

void QQuickTableView::layoutEditor() {
    if (!m_editor)
        return;
    const Cell *cell = cellAt(m_editCell.y(), m_editCell.x());
    if (!cell || !cell->item)
        return;
    if (m_editor->parentItem() != cell->item) {
        m_editor->setParent(cell->item);
        m_editor->setParentItem(cell->item);
    }
    m_editor->setPosition(QPointF());
    m_editor->setSize(cell->item->size());
}

void QQuickTableView::commitEditor() {
    if (!m_editor)
        return;
    if (QQuickTableViewAttached *attached = attachedFor(m_editor))
        emit attached->commit();
    closeEditor();
}

void QQuickTableView::closeEditor() {
    if (!m_editor && m_editCell.x() < 0)
        return;
    QQuickItem *editor = m_editor;
    m_editor = nullptr;
    m_editCell = QPoint(-1, -1);
    if (editor) {
        const bool hadFocus = editor->hasActiveFocus();
        editor->setFocus(false);
        disposeItem(editor);
        if (hadFocus && window())
            forceActiveFocus(Qt::OtherFocusReason);
    }
    updateCellStates();
}

/*
    \qmltype TableView
    \inqmlmodule QtQuick
    \brief Shows the cells of a table model, making delegates only for the cells in view.

    Implemented by QQuickTableView; see the Nt Quick overview for what is supported.
*/

#include "moc_qquicktableview_p.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
