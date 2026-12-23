// MIT License - see LICENSE
#pragma once

#include <QtCore/qabstractitemmodel.h>
#include <QtCore/qhash.h>
#include <QtCore/qlist.h>
#include <QtCore/qpointer.h>
#include <QtCore/qset.h>

#include "qquicktableview_p.h"

// A tree model seen as a table: the rows under the root, each followed by the rows of its children when it is
// expanded. Its columns are those of the tree's top level. It is built again whenever the tree changes shape.
class QQuickTreeModelFlattener : public QAbstractItemModel {
public:
    explicit QQuickTreeModelFlattener(QObject *parent = nullptr);
    ~QQuickTreeModelFlattener() override;

    void setSourceModel(QAbstractItemModel *model);
    QAbstractItemModel *sourceModel() const { return m_source; }
    void setRootIndex(const QModelIndex &root);
    QModelIndex rootIndex() const;

    // The index in the tree of the cell at (row, column) of the table.
    QModelIndex sourceIndex(int row, int column) const;
    // The row of the table that shows `index`, or -1 if it is not shown.
    int rowOf(const QModelIndex &index) const;
    int depth(int row) const { return m_depth.value(row, -1); }
    bool isExpanded(int row) const;
    bool isExpanded(const QModelIndex &index) const { return m_expanded.contains(index.siblingAtColumn(0)); }
    // Marks `index` expanded or collapsed; rebuild() then shows the change.
    void setExpanded(const QModelIndex &index, bool expanded);
    void collapseAll() { m_expanded.clear(); }
    void rebuild();

    QModelIndex index(int row, int column, const QModelIndex &parent = QModelIndex()) const override;
    QModelIndex parent(const QModelIndex &child) const override;
    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    int columnCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
    bool setData(const QModelIndex &index, const QVariant &value, int role = Qt::EditRole) override;
    Qt::ItemFlags flags(const QModelIndex &index) const override;
    QVariant headerData(int section, Qt::Orientation orientation, int role = Qt::DisplayRole) const override;
    QHash<int, QByteArray> roleNames() const override;

private:
    void append(const QModelIndex &parent, int depth);
    void sourceChanged();
    void sourceDataChanged(const QModelIndex &topLeft, const QModelIndex &bottomRight, const QList<int> &roles);

    QPointer<QAbstractItemModel> m_source;
    QPersistentModelIndex m_root;
    QList<QPersistentModelIndex> m_nodes; // column 0 of each row
    QList<int> m_depth;
    QHash<QModelIndex, int> m_rowOf;
    QSet<QPersistentModelIndex> m_expanded;
    QList<QMetaObject::Connection> m_connections;
    int m_columns = 0;
};

// TreeView: a TableView over a tree model, whose rows are the expanded part of the tree.
class QQuickTreeView : public QQuickTableView {
    Q_OBJECT
    Q_PROPERTY(QModelIndex rootIndex READ rootIndex WRITE setRootIndex RESET resetRootIndex NOTIFY rootIndexChanged)

public:
    explicit QQuickTreeView(QQuickItem *parent = nullptr);
    ~QQuickTreeView() override;

    QModelIndex rootIndex() const;
    void setRootIndex(const QModelIndex &index);
    void resetRootIndex();

    Q_INVOKABLE int depth(int row) const;
    Q_INVOKABLE bool hasChildren(int row) const;
    Q_INVOKABLE bool hasSiblings(int row) const;
    Q_INVOKABLE bool isExpanded(int row) const;
    Q_INVOKABLE void expand(int row);
    Q_INVOKABLE void collapse(int row);
    Q_INVOKABLE void toggleExpanded(int row);
    Q_INVOKABLE void expandRecursively(int row = -1, int depth = -1);
    Q_INVOKABLE void collapseRecursively(int row = -1);
    Q_INVOKABLE void expandToIndex(const QModelIndex &index);

    QModelIndex index(int row, int column) const override;
    int rowAtIndex(const QModelIndex &index) const override;
    int columnAtIndex(const QModelIndex &index) const override;

signals:
    void rootIndexChanged() { emitSignal(&QQuickTreeView::rootIndexChanged); }
    void expanded(int row, int depth) { emitSignal(&QQuickTreeView::expanded, row, depth); }
    void collapsed(int row, bool recursively) { emitSignal(&QQuickTreeView::collapsed, row, recursively); }

protected:
    QAbstractItemModel *resolveViewModel(const QVariant &model) override;
    QAbstractItemModel *selectionTargetModel() const override;
    QVariantMap cellEntry(int row, int column) const override;
    bool cellDoubleTapped(const QPoint &cell) override;
    void keyPressEvent(QKeyEvent *event) override;

private:
    // Builds the table again after a change of what is expanded, keeping the current cell.
    void expansionChanged();
    void expandFrom(const QModelIndex &index, int levels);
    void collapseFrom(const QModelIndex &index);

    QQuickTreeModelFlattener *m_flat = nullptr;
    QPersistentModelIndex m_rootIndex;
};
