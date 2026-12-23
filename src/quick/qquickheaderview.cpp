// MIT License - see LICENSE
#include "qquickheaderview_p.h"

#include <QtQml/qqmlcomponent.h>
#include <QtQml/qqml.h>
#include <QtQml/qqmlengine.h>

#include <algorithm>

// QQuickHeaderSectionModel

QQuickHeaderSectionModel::QQuickHeaderSectionModel(Qt::Orientation orientation, QObject *parent)
    : QAbstractTableModel(parent), m_orientation(orientation) {}

QQuickHeaderSectionModel::~QQuickHeaderSectionModel() { disconnectSource(); }

void QQuickHeaderSectionModel::disconnectSource() {
    for (const QMetaObject::Connection &c : std::as_const(m_connections))
        disconnect(c);
    m_connections.clear();
}

void QQuickHeaderSectionModel::reset() {
    beginResetModel();
    endResetModel();
}

void QQuickHeaderSectionModel::setSourceModel(QAbstractItemModel *model) {
    disconnectSource();
    m_array.setModel(QVariant());
    m_source = model;
    if (model) {
        const auto changed = [this] { reset(); };
        m_connections << connect(model, &QAbstractItemModel::rowsInserted, this, changed)
                      << connect(model, &QAbstractItemModel::rowsRemoved, this, changed)
                      << connect(model, &QAbstractItemModel::rowsMoved, this, changed)
                      << connect(model, &QAbstractItemModel::columnsInserted, this, changed)
                      << connect(model, &QAbstractItemModel::columnsRemoved, this, changed)
                      << connect(model, &QAbstractItemModel::columnsMoved, this, changed)
                      << connect(model, &QAbstractItemModel::modelReset, this, changed)
                      << connect(model, &QAbstractItemModel::layoutChanged, this, changed)
                      << connect(model, &QAbstractItemModel::headerDataChanged, this,
                                 [this](Qt::Orientation orientation, int first, int last) {
                                     if (orientation != m_orientation)
                                         return;
                                     const bool horizontal = m_orientation == Qt::Horizontal;
                                     emit dataChanged(horizontal ? index(0, first) : index(first, 0),
                                                      horizontal ? index(0, last) : index(last, 0));
                                 })
                      << connect(model, &QObject::destroyed, this, changed);
    }
    reset();
}

void QQuickHeaderSectionModel::setArray(const QVariant &array) {
    disconnectSource();
    m_source = nullptr;
    m_array.setModel(array);
    reset();
}

int QQuickHeaderSectionModel::sections() const {
    if (m_source)
        return m_orientation == Qt::Horizontal ? m_source->columnCount() : m_source->rowCount();
    return m_array.count();
}

int QQuickHeaderSectionModel::rowCount(const QModelIndex &parent) const {
    if (parent.isValid())
        return 0;
    const int n = sections();
    return m_orientation == Qt::Horizontal ? (n > 0 ? 1 : 0) : n;
}

int QQuickHeaderSectionModel::columnCount(const QModelIndex &parent) const {
    if (parent.isValid())
        return 0;
    const int n = sections();
    return m_orientation == Qt::Horizontal ? n : (n > 0 ? 1 : 0);
}

QVariant QQuickHeaderSectionModel::data(const QModelIndex &index, int role) const {
    if (!index.isValid())
        return {};
    const int section = m_orientation == Qt::Horizontal ? index.column() : index.row();
    if (m_source) {
        const QVariant value = m_source->headerData(section, m_orientation, role);
        // A model that gives no header text is numbered from 1, as Qt numbers sections.
        if (!value.isValid() && role == Qt::DisplayRole)
            return section + 1;
        return value;
    }
    if (role != Qt::DisplayRole && role != Qt::UserRole + 1)
        return {};
    return m_array.entry(section).value(QStringLiteral("modelData"));
}

QHash<int, QByteArray> QQuickHeaderSectionModel::roleNames() const {
    QHash<int, QByteArray> roles;
    if (m_source)
        roles = m_source->roleNames();
    else
        roles.insert(Qt::UserRole + 1, QByteArrayLiteral("modelData"));
    roles.insert(Qt::DisplayRole, QByteArrayLiteral("display"));
    return roles;
}

// QQuickHeaderViewBase

QQuickHeaderViewBase::QQuickHeaderViewBase(Qt::Orientation orientation, QQuickItem *parent)
    : QQuickTableView(parent), m_orientation(orientation) {
    setSyncDirection(orientation);
    if (orientation == Qt::Horizontal)
        setResizableColumns(true);
    else
        setResizableRows(true);
    setBoundsBehavior(StopAtBounds);
    setFlickableDirection(orientation == Qt::Horizontal ? HorizontalFlick : VerticalFlick);
    connect(this, &QQuickTableView::syncViewChanged, this, [this] {
        if (isComponentComplete() && !model().isValid())
            reloadModel();
    });
}

QQuickHeaderViewBase::~QQuickHeaderViewBase() = default;

void QQuickHeaderViewBase::setTextRole(const QString &role) {
    if (m_textRole == role)
        return;
    m_textRole = role;
    emit textRoleChanged();
    forceLayout();
}

void QQuickHeaderViewBase::componentComplete() {
    if (!delegate()) {
        // The built-in delegate, as the style would give it.
        if (QQmlEngine *engine = qmlEngine(this)) {
            auto *component = new QQmlComponent(engine, this);
            component->setData(m_orientation == Qt::Horizontal
                                   ? QByteArrayLiteral("import QtQuick.Controls\nHorizontalHeaderViewDelegate {}\n")
                                   : QByteArrayLiteral("import QtQuick.Controls\nVerticalHeaderViewDelegate {}\n"),
                               QUrl());
            setDelegate(component);
        }
    }
    QQuickTableView::componentComplete();
}

QAbstractItemModel *QQuickHeaderViewBase::resolveViewModel(const QVariant &model) {
    if (!m_sections)
        m_sections = new QQuickHeaderSectionModel(m_orientation, this);
    if (model.isValid() && !model.isNull()) {
        QAbstractItemModel *im = nullptr;
        if (model.metaType().flags() & QMetaType::PointerToQObject)
            im = qobject_cast<QAbstractItemModel *>(model.value<QObject *>());
        if (im) {
            // A table model gives its header data; another item model its own data.
            if (qobject_cast<QAbstractTableModel *>(im)) {
                m_sections->setSourceModel(im);
                return m_sections;
            }
            return im;
        }
        if (m_orientation == Qt::Vertical)
            return QQuickTableView::resolveViewModel(model);
        // An array runs along the row of a horizontal header.
        m_sections->setArray(model);
        return m_sections;
    }
    QAbstractItemModel *source = syncView() ? syncView()->viewModel() : nullptr;
    m_sections->setSourceModel(source);
    return source ? m_sections : nullptr;
}

void QQuickHeaderViewBase::syncViewLaidOut() {
    // The sync view may have a new model: the header shows its header data.
    if (model().isValid() || !syncView())
        return;
    QAbstractItemModel *source = syncView()->viewModel();
    if (!m_sections || m_sections->sourceModel() != source || (source && viewModel() != m_sections))
        reloadModel();
}

QVariantMap QQuickHeaderViewBase::cellEntry(int row, int column) const {
    QVariantMap props = QQuickTableView::cellEntry(row, column);
    props.insert(QStringLiteral("headerView"),
                 QVariant::fromValue<QObject *>(const_cast<QQuickHeaderViewBase *>(this)));
    return props;
}

QQuickHorizontalHeaderView::QQuickHorizontalHeaderView(QQuickItem *parent)
    : QQuickHeaderViewBase(Qt::Horizontal, parent) {}

QQuickVerticalHeaderView::QQuickVerticalHeaderView(QQuickItem *parent) : QQuickHeaderViewBase(Qt::Vertical, parent) {}

// QQuickHeaderViewDelegate

QQuickHeaderViewDelegate::QQuickHeaderViewDelegate(QQuickItem *parent) : QQuickTableViewDelegate(parent) {
    setPadding(8);
    setTopPadding(4);
    setBottomPadding(4);
    // A section is drawn as a flat button, with a line at its right and bottom edges between the sections.
    setDefaultBackground(makeVisual(
        [this](QPainter *painter, const QSizeF &size) {
            const QRectF r(QPointF(), size);
            painter->fillRect(r, isDown() ? QQuickControlColors::buttonDown() : QQuickControlColors::button());
            painter->setPen(QPen(QQuickControlColors::border(), 1));
            painter->drawLine(QPointF(r.right() - 0.5, r.top()), QPointF(r.right() - 0.5, r.bottom()));
            painter->drawLine(QPointF(r.left(), r.bottom() - 0.5), QPointF(r.right(), r.bottom() - 0.5));
        },
        40, 24));
    useDefaultLabel(Qt::AlignCenter);
}

void QQuickHeaderViewDelegate::setHeaderView(QQuickHeaderViewBase *view) {
    if (m_headerView == view)
        return;
    m_headerView = view;
    emit headerViewChanged();
    updateText();
}

void QQuickHeaderViewDelegate::updateText() {
    const QString role = m_headerView ? m_headerView->textRole() : QStringLiteral("display");
    setText(model().toMap().value(role.isEmpty() ? QStringLiteral("display") : role).toString());
}

/*
    \qmltype HorizontalHeaderView
    \inqmlmodule QtQuick.Controls
    \brief The column headers of a TableView.

    Implemented by QQuickHorizontalHeaderView; see the Nt Quick overview for what is supported.
*/

#include "moc_qquickheaderview_p.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
