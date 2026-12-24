// MIT License - see LICENSE
#pragma once

#include "qquickdelegates_p.h"
#include "qquicktreeview_p.h"

#include <QtCore/qpointer.h>
#include <QtCore/qvariant.h>

// TableViewDelegate: a cell of a TableView that shows the display role of its model, highlighted when selected.
class QQuickTableViewDelegate : public QQuickItemDelegate {
    Q_OBJECT
    Q_PROPERTY(bool current READ isCurrent WRITE setCurrent NOTIFY currentChanged REQUIRED)
    Q_PROPERTY(bool selected READ isSelected WRITE setSelected NOTIFY selectedChanged REQUIRED)
    Q_PROPERTY(bool editing READ isEditing WRITE setEditing NOTIFY editingChanged REQUIRED)
    Q_PROPERTY(QVariant model READ model WRITE setModel NOTIFY modelChanged REQUIRED)
    Q_PROPERTY(QQuickTableView *tableView READ tableView NOTIFY tableViewChanged)

public:
    explicit QQuickTableViewDelegate(QQuickItem *parent = nullptr);

    bool isCurrent() const { return m_current; }
    void setCurrent(bool current);
    bool isSelected() const { return m_selected; }
    void setSelected(bool selected);
    bool isEditing() const { return m_editing; }
    void setEditing(bool editing);
    QVariant model() const { return m_model; }
    void setModel(const QVariant &model);
    QQuickTableView *tableView() const;

signals:
    void currentChanged() { emitSignal(&QQuickTableViewDelegate::currentChanged); }
    void selectedChanged() { emitSignal(&QQuickTableViewDelegate::selectedChanged); }
    void editingChanged() { emitSignal(&QQuickTableViewDelegate::editingChanged); }
    void modelChanged() { emitSignal(&QQuickTableViewDelegate::modelChanged); }
    void tableViewChanged() { emitSignal(&QQuickTableViewDelegate::tableViewChanged); }

protected:
    void componentComplete() override;
    QColor defaultLabelColor() const override;
    // The text the delegate shows: the display role of its model.
    virtual void updateText();

private:
    QVariant m_model;
    bool m_current = false;
    bool m_selected = false;
    bool m_editing = false;
};

// TreeViewDelegate: a cell of a TreeView; in the tree's column it is indented by its depth and has an indicator
// that expands and collapses its row.
class QQuickTreeViewDelegate : public QQuickTableViewDelegate {
    Q_OBJECT
    Q_PROPERTY(QQuickTreeView *treeView READ treeView WRITE setTreeView NOTIFY treeViewChanged REQUIRED)
    Q_PROPERTY(bool isTreeNode READ isTreeNode WRITE setIsTreeNode NOTIFY isTreeNodeChanged REQUIRED)
    Q_PROPERTY(bool expanded READ isExpanded WRITE setExpanded NOTIFY expandedChanged REQUIRED)
    Q_PROPERTY(bool hasChildren READ hasChildren WRITE setHasChildren NOTIFY hasChildrenChanged REQUIRED)
    Q_PROPERTY(int depth READ depth WRITE setDepth NOTIFY depthChanged REQUIRED)
    Q_PROPERTY(qreal indentation READ indentation WRITE setIndentation NOTIFY indentationChanged)
    Q_PROPERTY(qreal leftMargin READ leftMargin WRITE setLeftMargin NOTIFY leftMarginChanged)
    Q_PROPERTY(qreal rightMargin READ rightMargin WRITE setRightMargin NOTIFY rightMarginChanged)

public:
    explicit QQuickTreeViewDelegate(QQuickItem *parent = nullptr);

    QQuickTreeView *treeView() const { return m_treeView; }
    void setTreeView(QQuickTreeView *view);
    bool isTreeNode() const { return m_isTreeNode; }
    void setIsTreeNode(bool isTreeNode);
    bool isExpanded() const { return m_expanded; }
    void setExpanded(bool expanded);
    bool hasChildren() const { return m_hasChildren; }
    void setHasChildren(bool hasChildren);
    int depth() const { return m_depth; }
    void setDepth(int depth);
    qreal indentation() const { return m_indentation; }
    void setIndentation(qreal indentation);
    qreal leftMargin() const { return m_leftMargin; }
    void setLeftMargin(qreal margin);
    qreal rightMargin() const { return m_rightMargin; }
    void setRightMargin(qreal margin);

signals:
    void treeViewChanged() { emitSignal(&QQuickTreeViewDelegate::treeViewChanged); }
    void isTreeNodeChanged() { emitSignal(&QQuickTreeViewDelegate::isTreeNodeChanged); }
    void expandedChanged() { emitSignal(&QQuickTreeViewDelegate::expandedChanged); }
    void hasChildrenChanged() { emitSignal(&QQuickTreeViewDelegate::hasChildrenChanged); }
    void depthChanged() { emitSignal(&QQuickTreeViewDelegate::depthChanged); }
    void indentationChanged() { emitSignal(&QQuickTreeViewDelegate::indentationChanged); }
    void leftMarginChanged() { emitSignal(&QQuickTreeViewDelegate::leftMarginChanged); }
    void rightMarginChanged() { emitSignal(&QQuickTreeViewDelegate::rightMarginChanged); }

protected:
    QRectF contentRect() const override;
    QSizeF implicitControlSize() const override;
    void layoutIndicator() override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;

private:
    // Indents the content by the depth, past the indicator, and shows the indicator for rows with children.
    void updateIndent();
    QRectF indicatorRect() const;

    QPointer<QQuickTreeView> m_treeView;
    qreal m_indentation = 18;
    qreal m_leftMargin = 4;
    qreal m_rightMargin = 4;
    int m_depth = 0;
    bool m_isTreeNode = false;
    bool m_expanded = false;
    bool m_hasChildren = false;
    bool m_pressOnIndicator = false;
};
