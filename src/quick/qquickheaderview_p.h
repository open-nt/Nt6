// MIT License - see LICENSE
#pragma once

#include "qquicktableview_p.h"
#include "qquicktableviewdelegate_p.h"

#include <QtCore/qabstractitemmodel.h>
#include <QtCore/qpointer.h>

// The sections of a header as a table of one row (or one column): the header data of a model, or the entries of
// an array, a number or a string list.
class QQuickHeaderSectionModel : public QAbstractTableModel {
public:
    QQuickHeaderSectionModel(Qt::Orientation orientation, QObject *parent);
    ~QQuickHeaderSectionModel() override;

    // Shows the header data of `model` in the header's orientation.
    void setSourceModel(QAbstractItemModel *model);
    // Shows the entries of `array`, one per section.
    void setArray(const QVariant &array);
    QAbstractItemModel *sourceModel() const { return m_source; }

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    int columnCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
    QHash<int, QByteArray> roleNames() const override;

private:
    int sections() const;
    void disconnectSource();
    void reset();

    Qt::Orientation m_orientation;
    QPointer<QAbstractItemModel> m_source;
    QtQuickPrivate::ModelAdaptor m_array;
    QList<QMetaObject::Connection> m_connections;
};

// What HorizontalHeaderView and VerticalHeaderView share: a TableView of one row or one column, kept in step with
// its syncView in one direction, that shows the header data of the sync view's model unless it has a model of
// its own.
class QQuickHeaderViewBase : public QQuickTableView {
    Q_OBJECT
    Q_PROPERTY(QString textRole READ textRole WRITE setTextRole NOTIFY textRoleChanged)

public:
    QQuickHeaderViewBase(Qt::Orientation orientation, QQuickItem *parent);
    ~QQuickHeaderViewBase() override;

    QString textRole() const { return m_textRole; }
    void setTextRole(const QString &role);
    Qt::Orientation orientation() const { return m_orientation; }

signals:
    void textRoleChanged() { emitSignal(&QQuickHeaderViewBase::textRoleChanged); }

protected:
    void componentComplete() override;
    QAbstractItemModel *resolveViewModel(const QVariant &model) override;
    QVariantMap cellEntry(int row, int column) const override;
    void syncViewLaidOut() override;

private:
    Qt::Orientation m_orientation;
    QQuickHeaderSectionModel *m_sections = nullptr;
    QString m_textRole = QStringLiteral("display");
};

// HorizontalHeaderView: the column headers of a TableView.
class QQuickHorizontalHeaderView : public QQuickHeaderViewBase {
    Q_OBJECT

public:
    explicit QQuickHorizontalHeaderView(QQuickItem *parent = nullptr);
};

// VerticalHeaderView: the row headers of a TableView.
class QQuickVerticalHeaderView : public QQuickHeaderViewBase {
    Q_OBJECT

public:
    explicit QQuickVerticalHeaderView(QQuickItem *parent = nullptr);
};

// HorizontalHeaderViewDelegate and VerticalHeaderViewDelegate: a section of a header that shows the role of its
// header view's textRole.
class QQuickHeaderViewDelegate : public QQuickTableViewDelegate {
    Q_OBJECT
    Q_PROPERTY(QQuickHeaderViewBase *headerView READ headerView WRITE setHeaderView NOTIFY headerViewChanged REQUIRED)
    Q_PROPERTY(Qt::Orientation orientation READ orientation NOTIFY headerViewChanged)

public:
    explicit QQuickHeaderViewDelegate(QQuickItem *parent = nullptr);

    QQuickHeaderViewBase *headerView() const { return m_headerView; }
    void setHeaderView(QQuickHeaderViewBase *view);
    Qt::Orientation orientation() const { return m_headerView ? m_headerView->orientation() : Qt::Horizontal; }

signals:
    void headerViewChanged() { emitSignal(&QQuickHeaderViewDelegate::headerViewChanged); }

protected:
    void updateText() override;

private:
    QPointer<QQuickHeaderViewBase> m_headerView;
};
