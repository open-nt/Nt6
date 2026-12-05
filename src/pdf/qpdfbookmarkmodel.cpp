// MIT License - see LICENSE
#include <QtPdf/qpdfbookmarkmodel.h>

#include "qpdfaccess_p.h"

#include <QtCore/qpointer.h>
#include <QtPdf/qpdfdocument.h>

using namespace QtPdfPrivate;

/*!
    \class QPdfBookmarkModel
    \brief The QPdfBookmarkModel class holds a tree of the bookmarks (the outline) of a PDF document.
    \since 6.3

    Each row is an entry of the outline of the document. Show it in a tree view, and jump to the page of the
    entry that the user picks:

    \code
    auto *bookmarks = new QPdfBookmarkModel(this);
    bookmarks->setDocument(document);
    treeView->setModel(bookmarks);
    connect(treeView, &QTreeView::activated, this, [this](const QModelIndex &index) {
        const int page = index.data(int(QPdfBookmarkModel::Role::Page)).toInt();
        const QPointF location = index.data(int(QPdfBookmarkModel::Role::Location)).toPointF();
        view->pageNavigator()->jump(page, location);
    });
    \endcode

    The model follows its document: it is rebuilt when the document is loaded or closed.

    \differences
    None.
    \enddifferences
*/

/*!
    \enum QPdfBookmarkModel::Role

    This enum lists the roles of the model.

    \value Title The title of the entry, also given for Qt::DisplayRole.
    \value Level The depth of the entry in the tree, 0 at the top.
    \value Page The page that the entry leads to, or -1.
    \value Location The place on the page that the entry leads to, in points.
    \value Zoom The zoom factor that the entry asks for, or 0.
    \omitvalue NRoles
*/

namespace {

struct Node {
    QString title;
    int level = 0;
    Destination destination;
    int parent = -1;
    int row = 0;
    std::vector<int> children;
};

void addItems(const std::vector<OutlineItem> &items, int parent, int level, std::vector<Node> &nodes,
              std::vector<int> &top) {
    for (const OutlineItem &item : items) {
        const auto index = static_cast<int>(nodes.size());
        Node node;
        node.title = item.title;
        node.level = level;
        node.destination = item.destination;
        node.parent = parent;
        std::vector<int> &siblings = parent < 0 ? top : nodes[static_cast<std::size_t>(parent)].children;
        node.row = static_cast<int>(siblings.size());
        siblings.push_back(index);
        nodes.push_back(node);
        addItems(item.children, index, level + 1, nodes, top);
    }
}

} // namespace

struct QPdfBookmarkModel::Data {
    QPointer<QPdfDocument> document;
    QMetaObject::Connection connection;
    std::vector<Node> nodes;
    std::vector<int> top;
};

/*!
    Constructs an empty model with the given \a parent.
*/
QPdfBookmarkModel::QPdfBookmarkModel(QObject *parent) : QAbstractItemModel(parent), d(std::make_unique<Data>()) {}

/*!
    Destroys the model.
*/
QPdfBookmarkModel::~QPdfBookmarkModel() = default;

/*!
    Returns the document whose outline the model holds.
*/
QPdfDocument *QPdfBookmarkModel::document() const { return d->document; }

/*!
    Sets the document whose outline the model holds to \a document.
*/
void QPdfBookmarkModel::setDocument(QPdfDocument *document) {
    if (d->document == document)
        return;
    QObject::disconnect(d->connection);
    d->document = document;
    if (document)
        d->connection = connect(document, &QPdfDocument::statusChanged, this, [this](QPdfDocument::Status status) {
            if (status == QPdfDocument::Status::Ready || status == QPdfDocument::Status::Null)
                rebuild();
        });
    emit documentChanged(document);
    rebuild();
}

void QPdfBookmarkModel::rebuild() {
    beginResetModel();
    d->nodes.clear();
    d->top.clear();
    if (const std::shared_ptr<DocumentData> data = Access::data(d->document))
        addItems(data->outline(), -1, 0, d->nodes, d->top);
    endResetModel();
}

/*!
    \reimp
*/
QVariant QPdfBookmarkModel::data(const QModelIndex &index, int role) const {
    if (!index.isValid() || index.internalId() == 0 || index.internalId() > d->nodes.size())
        return QVariant();
    const Node &node = d->nodes[static_cast<std::size_t>(index.internalId() - 1)];
    switch (role) {
    case Qt::DisplayRole:
    case static_cast<int>(Role::Title):
        return node.title;
    case static_cast<int>(Role::Level):
        return node.level;
    case static_cast<int>(Role::Page):
        return node.destination.page;
    case static_cast<int>(Role::Location):
        return node.destination.location;
    case static_cast<int>(Role::Zoom):
        return node.destination.zoom;
    default:
        return QVariant();
    }
}

/*!
    \reimp
*/
QModelIndex QPdfBookmarkModel::index(int row, int column, const QModelIndex &parent) const {
    if (column != 0 || row < 0)
        return QModelIndex();
    const std::vector<int> *children = &d->top;
    if (parent.isValid()) {
        if (parent.internalId() == 0 || parent.internalId() > d->nodes.size())
            return QModelIndex();
        children = &d->nodes[static_cast<std::size_t>(parent.internalId() - 1)].children;
    }
    if (static_cast<std::size_t>(row) >= children->size())
        return QModelIndex();
    return createIndex(row, 0, static_cast<quintptr>((*children)[static_cast<std::size_t>(row)]) + 1);
}

/*!
    \reimp
*/
QModelIndex QPdfBookmarkModel::parent(const QModelIndex &index) const {
    if (!index.isValid() || index.internalId() == 0 || index.internalId() > d->nodes.size())
        return QModelIndex();
    const int parent = d->nodes[static_cast<std::size_t>(index.internalId() - 1)].parent;
    if (parent < 0)
        return QModelIndex();
    return createIndex(d->nodes[static_cast<std::size_t>(parent)].row, 0, static_cast<quintptr>(parent) + 1);
}

/*!
    \reimp
*/
int QPdfBookmarkModel::rowCount(const QModelIndex &parent) const {
    if (!parent.isValid())
        return static_cast<int>(d->top.size());
    if (parent.column() != 0 || parent.internalId() == 0 || parent.internalId() > d->nodes.size())
        return 0;
    return static_cast<int>(d->nodes[static_cast<std::size_t>(parent.internalId() - 1)].children.size());
}

/*!
    \reimp
*/
int QPdfBookmarkModel::columnCount(const QModelIndex &parent) const {
    Q_UNUSED(parent);
    return 1;
}

/*!
    \reimp
*/
QHash<int, QByteArray> QPdfBookmarkModel::roleNames() const {
    QHash<int, QByteArray> names;
    names.insert(static_cast<int>(Role::Title), "title");
    names.insert(static_cast<int>(Role::Level), "level");
    names.insert(static_cast<int>(Role::Page), "page");
    names.insert(static_cast<int>(Role::Location), "location");
    names.insert(static_cast<int>(Role::Zoom), "zoom");
    return names;
}

/*!
    \fn void QPdfBookmarkModel::documentChanged(QPdfDocument *document)

    This signal is emitted when the document of the model changes to \a document.
*/

#include "moc_qpdfbookmarkmodel.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
