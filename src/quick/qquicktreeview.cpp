// MIT License - see LICENSE
#include "qquicktreeview_p.h"

#include <QtCore/qdebug.h>
#include <QtGui/qevent.h>

#include <algorithm>

// QQuickTreeModelFlattener

QQuickTreeModelFlattener::QQuickTreeModelFlattener(QObject *parent) : QAbstractItemModel(parent) {}

QQuickTreeModelFlattener::~QQuickTreeModelFlattener() {
    for (const QMetaObject::Connection &c : std::as_const(m_connections))
        disconnect(c);
}

void QQuickTreeModelFlattener::setSourceModel(QAbstractItemModel *model) {
    if (m_source == model)
        return;
    for (const QMetaObject::Connection &c : std::as_const(m_connections))
        disconnect(c);
    m_connections.clear();
    m_source = model;
    m_expanded.clear();
    m_root = QModelIndex();
    if (model) {
        const auto changed = [this] { sourceChanged(); };
        m_connections << connect(model, &QAbstractItemModel::rowsInserted, this, changed)
                      << connect(model, &QAbstractItemModel::rowsRemoved, this, changed)
                      << connect(model, &QAbstractItemModel::rowsMoved, this, changed)
                      << connect(model, &QAbstractItemModel::columnsInserted, this, changed)
                      << connect(model, &QAbstractItemModel::columnsRemoved, this, changed)
                      << connect(model, &QAbstractItemModel::columnsMoved, this, changed)
                      << connect(model, &QAbstractItemModel::modelReset, this, changed)
                      << connect(model, &QAbstractItemModel::layoutChanged, this, changed)
                      << connect(model, &QAbstractItemModel::dataChanged, this,
                                 [this](const QModelIndex &topLeft, const QModelIndex &bottomRight,
                                        const QList<int> &roles) { sourceDataChanged(topLeft, bottomRight, roles); })
                      << connect(model, &QObject::destroyed, this, changed);
    }
    rebuild();
}

QModelIndex QQuickTreeModelFlattener::rootIndex() const {
    return m_source && m_root.isValid() && m_root.model() == m_source ? QModelIndex(m_root) : QModelIndex();
}

void QQuickTreeModelFlattener::setRootIndex(const QModelIndex &root) {
    if (QModelIndex(m_root) == root)
        return;
    m_root = root;
    rebuild();
}

void QQuickTreeModelFlattener::sourceChanged() {
    // A model that was reset has none of its old indexes; the persistent ones it moved stay expanded.
    QSet<QPersistentModelIndex> kept;
    for (const QPersistentModelIndex &index : std::as_const(m_expanded))
        if (index.isValid())
            kept.insert(index);
    m_expanded = kept;
    rebuild();
}

void QQuickTreeModelFlattener::sourceDataChanged(const QModelIndex &topLeft, const QModelIndex &bottomRight,
                                                 const QList<int> &roles) {
    if (!topLeft.isValid() || !bottomRight.isValid())
        return;
    const QModelIndex parent = topLeft.parent();
    for (int r = topLeft.row(); r <= bottomRight.row(); ++r) {
        const int row = rowOf(m_source->index(r, 0, parent));
        if (row < 0)
            continue;
        emit dataChanged(index(row, std::max(0, topLeft.column())),
                         index(row, std::min(m_columns - 1, bottomRight.column())), roles);
    }
}

void QQuickTreeModelFlattener::append(const QModelIndex &parent, int depth) {
    const int n = m_source->rowCount(parent);
    for (int r = 0; r < n; ++r) {
        const QModelIndex child = m_source->index(r, 0, parent);
        m_rowOf.insert(child, static_cast<int>(m_nodes.size()));
        m_nodes.append(QPersistentModelIndex(child));
        m_depth.append(depth);
        if (m_expanded.contains(child) && m_source->hasChildren(child))
            append(child, depth + 1);
    }
}

void QQuickTreeModelFlattener::rebuild() {
    beginResetModel();
    m_nodes.clear();
    m_depth.clear();
    m_rowOf.clear();
    m_columns = 0;
    if (m_source) {
        const QModelIndex root = rootIndex();
        m_columns = m_source->columnCount(root);
        append(root, 0);
    }
    endResetModel();
}

QModelIndex QQuickTreeModelFlattener::sourceIndex(int row, int column) const {
    if (!m_source || row < 0 || row >= m_nodes.size() || column < 0 || column >= m_columns)
        return {};
    const QModelIndex node = m_nodes.at(row);
    return column == 0 ? node : node.siblingAtColumn(column);
}

int QQuickTreeModelFlattener::rowOf(const QModelIndex &index) const {
    if (!index.isValid() || index.model() != m_source)
        return -1;
    return m_rowOf.value(index.siblingAtColumn(0), -1);
}

bool QQuickTreeModelFlattener::isExpanded(int row) const {
    const QModelIndex node = sourceIndex(row, 0);
    return node.isValid() && m_expanded.contains(node);
}

void QQuickTreeModelFlattener::setExpanded(const QModelIndex &index, bool expanded) {
    const QModelIndex node = index.siblingAtColumn(0);
    if (!node.isValid())
        return;
    if (expanded)
        m_expanded.insert(QPersistentModelIndex(node));
    else
        m_expanded.remove(QPersistentModelIndex(node));
}

QModelIndex QQuickTreeModelFlattener::index(int row, int column, const QModelIndex &parent) const {
    if (parent.isValid() || row < 0 || row >= m_nodes.size() || column < 0 || column >= m_columns)
        return {};
    return createIndex(row, column);
}

QModelIndex QQuickTreeModelFlattener::parent(const QModelIndex &) const { return {}; }

int QQuickTreeModelFlattener::rowCount(const QModelIndex &parent) const {
    return parent.isValid() ? 0 : static_cast<int>(m_nodes.size());
}

int QQuickTreeModelFlattener::columnCount(const QModelIndex &parent) const { return parent.isValid() ? 0 : m_columns; }

QVariant QQuickTreeModelFlattener::data(const QModelIndex &index, int role) const {
    const QModelIndex source = sourceIndex(index.row(), index.column());
    return source.isValid() ? m_source->data(source, role) : QVariant();
}

bool QQuickTreeModelFlattener::setData(const QModelIndex &index, const QVariant &value, int role) {
    const QModelIndex source = sourceIndex(index.row(), index.column());
    return source.isValid() && m_source->setData(source, value, role);
}

Qt::ItemFlags QQuickTreeModelFlattener::flags(const QModelIndex &index) const {
    const QModelIndex source = sourceIndex(index.row(), index.column());
    return source.isValid() ? m_source->flags(source) : Qt::NoItemFlags;
}

QVariant QQuickTreeModelFlattener::headerData(int section, Qt::Orientation orientation, int role) const {
    if (!m_source)
        return {};
    if (orientation == Qt::Horizontal)
        return m_source->headerData(section, orientation, role);
    return QAbstractItemModel::headerData(section, orientation, role);
}

QHash<int, QByteArray> QQuickTreeModelFlattener::roleNames() const {
    return m_source ? m_source->roleNames() : QAbstractItemModel::roleNames();
}

// QQuickTreeView

QQuickTreeView::QQuickTreeView(QQuickItem *parent) : QQuickTableView(parent) {
    // A double tap expands and collapses rows, so editing starts with a key.
    setEditTriggers(EditKeyPressed);
}

QQuickTreeView::~QQuickTreeView() = default;

QAbstractItemModel *QQuickTreeView::resolveViewModel(const QVariant &model) {
    QAbstractItemModel *source = nullptr;
    if (model.metaType().flags() & QMetaType::PointerToQObject)
        source = qobject_cast<QAbstractItemModel *>(model.value<QObject *>());
    if (!source && model.isValid() && !model.isNull())
        qWarning() << "TreeView: the model must be a QAbstractItemModel";
    if (!m_flat)
        m_flat = new QQuickTreeModelFlattener(this);
    m_flat->setSourceModel(source);
    m_flat->setRootIndex(m_rootIndex.model() == source ? QModelIndex(m_rootIndex) : QModelIndex());
    return source ? m_flat : nullptr;
}

QAbstractItemModel *QQuickTreeView::selectionTargetModel() const { return m_flat ? m_flat->sourceModel() : nullptr; }

QModelIndex QQuickTreeView::rootIndex() const { return m_flat ? m_flat->rootIndex() : QModelIndex(m_rootIndex); }

void QQuickTreeView::setRootIndex(const QModelIndex &index) {
    if (QModelIndex(m_rootIndex) == index)
        return;
    m_rootIndex = index;
    if (m_flat && m_flat->sourceModel() && (!index.isValid() || index.model() == m_flat->sourceModel()))
        m_flat->setRootIndex(index);
    emit rootIndexChanged();
}

void QQuickTreeView::resetRootIndex() { setRootIndex(QModelIndex()); }

QModelIndex QQuickTreeView::index(int row, int column) const {
    return m_flat ? m_flat->sourceIndex(row, column) : QModelIndex();
}

int QQuickTreeView::rowAtIndex(const QModelIndex &index) const { return m_flat ? m_flat->rowOf(index) : -1; }

int QQuickTreeView::columnAtIndex(const QModelIndex &index) const {
    return rowAtIndex(index) >= 0 ? index.column() : -1;
}

int QQuickTreeView::depth(int row) const { return m_flat ? m_flat->depth(row) : -1; }

bool QQuickTreeView::hasChildren(int row) const {
    const QModelIndex node = index(row, 0);
    return node.isValid() && node.model()->hasChildren(node);
}

bool QQuickTreeView::hasSiblings(int row) const {
    const QModelIndex node = index(row, 0);
    return node.isValid() && node.model()->rowCount(node.parent()) > 1;
}

bool QQuickTreeView::isExpanded(int row) const { return m_flat && m_flat->isExpanded(row); }

void QQuickTreeView::expansionChanged() {
    if (m_flat)
        m_flat->rebuild();
}

void QQuickTreeView::expand(int row) {
    const QModelIndex node = index(row, 0);
    if (!node.isValid() || m_flat->isExpanded(node))
        return;
    QAbstractItemModel *source = m_flat->sourceModel();
    if (source->canFetchMore(node))
        source->fetchMore(node);
    if (!source->hasChildren(node))
        return;
    m_flat->setExpanded(node, true);
    expansionChanged();
    emit expanded(row, 1);
}

void QQuickTreeView::collapse(int row) {
    const QModelIndex node = index(row, 0);
    if (!node.isValid() || !m_flat->isExpanded(node))
        return;
    m_flat->setExpanded(node, false);
    expansionChanged();
    emit collapsed(row, false);
}

void QQuickTreeView::toggleExpanded(int row) {
    if (isExpanded(row))
        collapse(row);
    else
        expand(row);
}

void QQuickTreeView::expandFrom(const QModelIndex &node, int levels) {
    QAbstractItemModel *source = m_flat->sourceModel();
    if (levels == 0 || !source->hasChildren(node))
        return;
    m_flat->setExpanded(node, true);
    const int n = source->rowCount(node);
    for (int r = 0; r < n; ++r)
        expandFrom(source->index(r, 0, node), levels < 0 ? levels : levels - 1);
}

void QQuickTreeView::collapseFrom(const QModelIndex &node) {
    QAbstractItemModel *source = m_flat->sourceModel();
    m_flat->setExpanded(node, false);
    const int n = source->rowCount(node);
    for (int r = 0; r < n; ++r)
        collapseFrom(source->index(r, 0, node));
}

void QQuickTreeView::expandRecursively(int row, int depth) {
    if (!m_flat || !m_flat->sourceModel() || depth == 0)
        return;
    QAbstractItemModel *source = m_flat->sourceModel();
    if (row < 0) {
        const QModelIndex root = m_flat->rootIndex();
        const int n = source->rowCount(root);
        for (int r = 0; r < n; ++r)
            expandFrom(source->index(r, 0, root), depth);
    } else {
        const QModelIndex node = index(row, 0);
        if (!node.isValid())
            return;
        expandFrom(node, depth);
    }
    expansionChanged();
    emit expanded(row, depth);
}

void QQuickTreeView::collapseRecursively(int row) {
    if (!m_flat || !m_flat->sourceModel())
        return;
    if (row < 0) {
        m_flat->collapseAll();
    } else {
        const QModelIndex node = index(row, 0);
        if (!node.isValid())
            return;
        collapseFrom(node);
    }
    expansionChanged();
    emit collapsed(row, true);
}

void QQuickTreeView::expandToIndex(const QModelIndex &target) {
    if (!m_flat || !target.isValid() || target.model() != m_flat->sourceModel())
        return;
    const QModelIndex root = m_flat->rootIndex();
    int levels = 0;
    bool underRoot = false;
    for (QModelIndex p = target.parent();; p = p.parent()) {
        if (p == root) {
            underRoot = true;
            break;
        }
        if (!p.isValid())
            break;
        m_flat->setExpanded(p, true);
        ++levels;
    }
    if (!underRoot) {
        qWarning() << "TreeView::expandToIndex(): the index is not under the root";
        return;
    }
    expansionChanged();
    emit expanded(rowAtIndex(target), levels);
}

QVariantMap QQuickTreeView::cellEntry(int row, int column) const {
    QVariantMap props = QQuickTableView::cellEntry(row, column);
    props.insert(QStringLiteral("treeView"), QVariant::fromValue<QObject *>(const_cast<QQuickTreeView *>(this)));
    props.insert(QStringLiteral("isTreeNode"), column == 0);
    props.insert(QStringLiteral("expanded"), isExpanded(row));
    props.insert(QStringLiteral("hasChildren"), hasChildren(row));
    props.insert(QStringLiteral("depth"), depth(row));
    return props;
}

bool QQuickTreeView::cellDoubleTapped(const QPoint &cell) {
    if ((editTriggers() & DoubleTapped) || !pointerNavigationEnabled())
        return false;
    toggleExpanded(cell.y());
    return true;
}

void QQuickTreeView::keyPressEvent(QKeyEvent *event) {
    const int row = currentRow();
    if (isEditing() || !keyNavigationEnabled() || row < 0 || (event->modifiers() & ~Qt::KeypadModifier)) {
        QQuickTableView::keyPressEvent(event);
        return;
    }
    switch (event->key()) {
    case Qt::Key_Space:
        toggleExpanded(row);
        event->accept();
        return;
    case Qt::Key_Right:
        if (hasChildren(row) && !isExpanded(row)) {
            expand(row);
            event->accept();
            return;
        }
        break;
    case Qt::Key_Left:
        if (isExpanded(row)) {
            collapse(row);
            event->accept();
            return;
        }
        break;
    default:
        break;
    }
    QQuickTableView::keyPressEvent(event);
}

/*
    \qmltype TreeView
    \inqmlmodule QtQuick
    \brief Shows a tree model as rows that expand and collapse.

    Implemented by QQuickTreeView; see the Nt Quick overview for what is supported.
*/

#include "moc_qquicktreeview_p.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
