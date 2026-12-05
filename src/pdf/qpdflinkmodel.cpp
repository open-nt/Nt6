// MIT License - see LICENSE
#include <QtPdf/qpdflinkmodel.h>

#include "qpdfaccess_p.h"

#include <QtCore/qpointer.h>
#include <QtPdf/qpdfdocument.h>

using namespace QtPdfPrivate;

/*!
    \class QPdfLinkModel
    \brief The QPdfLinkModel class holds the links of one page of a PDF document.
    \since 6.6

    Each row is a link annotation of page(): a region of the page that leads to another place in the document
    or to a URL. linkAt() finds the link under a point, to follow it when the user clicks:

    \code
    QPdfLinkModel links;
    links.setDocument(&document);
    links.setPage(3);
    for (int row = 0; row < links.rowCount(); ++row) {
        const QModelIndex index = links.index(row);
        qDebug() << index.data(int(QPdfLinkModel::Role::Rectangle)).toRectF()
                 << index.data(int(QPdfLinkModel::Role::Url)).toUrl();
    }
    \endcode

    \differences
    Only link annotations are read: URLs written as plain text in a page are not turned into links.
    \enddifferences
*/

/*!
    \enum QPdfLinkModel::Role

    This enum lists the roles of the model.

    \value Link The link, as a QPdfLink.
    \value Rectangle The region of the page that the link covers, in points.
    \value Url The URL that the link leads to, if it leads outside the document.
    \value Page The page that the link leads to, or -1.
    \value Location The place on that page, in points.
    \value Zoom The zoom factor that the link asks for, or 0.
    \omitvalue NRoles
*/

struct QPdfLinkModel::Data {
    QPointer<QPdfDocument> document;
    QMetaObject::Connection connection;
    int page = 0;
    QList<QPdfLink> links;
};

/*!
    Constructs an empty model with the given \a parent.
*/
QPdfLinkModel::QPdfLinkModel(QObject *parent) : QAbstractListModel(parent), d(std::make_unique<Data>()) {}

/*!
    Destroys the model.
*/
QPdfLinkModel::~QPdfLinkModel() = default;

void QPdfLinkModel::update() {
    beginResetModel();
    d->links.clear();
    if (const std::shared_ptr<DocumentData> data = Access::data(d->document)) {
        for (const PageLink &pageLink : data->links(d->page)) {
            Access::LinkData link;
            link.page = pageLink.destination.page;
            link.location = pageLink.destination.location;
            link.zoom = pageLink.destination.zoom;
            link.url = pageLink.url;
            link.rectangles.append(pageLink.rect);
            d->links.append(Access::link(link));
        }
    }
    endResetModel();
}

/*!
    Returns the document whose links the model holds.
*/
QPdfDocument *QPdfLinkModel::document() const { return d->document; }

/*!
    Returns the page whose links the model holds.
*/
int QPdfLinkModel::page() const { return d->page; }

/*!
    Returns the link whose region contains \a point, in points from the top left of the page, or an invalid link.
*/
QPdfLink QPdfLinkModel::linkAt(QPointF point) const {
    for (const QPdfLink &link : d->links) {
        for (const QRectF &r : link.rectangles()) {
            if (r.contains(point))
                return link;
        }
    }
    return QPdfLink();
}

/*!
    \reimp
*/
QHash<int, QByteArray> QPdfLinkModel::roleNames() const {
    QHash<int, QByteArray> names;
    names.insert(static_cast<int>(Role::Link), "link");
    names.insert(static_cast<int>(Role::Rectangle), "rectangle");
    names.insert(static_cast<int>(Role::Url), "url");
    names.insert(static_cast<int>(Role::Page), "page");
    names.insert(static_cast<int>(Role::Location), "location");
    names.insert(static_cast<int>(Role::Zoom), "zoom");
    return names;
}

/*!
    \reimp
*/
int QPdfLinkModel::rowCount(const QModelIndex &parent) const {
    return parent.isValid() ? 0 : static_cast<int>(d->links.size());
}

/*!
    \reimp
*/
QVariant QPdfLinkModel::data(const QModelIndex &index, int role) const {
    if (!index.isValid() || index.row() < 0 || index.row() >= d->links.size())
        return QVariant();
    const QPdfLink &link = d->links.at(index.row());
    switch (role) {
    case static_cast<int>(Role::Link):
        return QVariant::fromValue(link);
    case static_cast<int>(Role::Rectangle):
        return link.rectangles().value(0);
    case static_cast<int>(Role::Url):
        return link.url();
    case static_cast<int>(Role::Page):
        return link.page();
    case static_cast<int>(Role::Location):
        return link.location();
    case static_cast<int>(Role::Zoom):
        return link.zoom();
    default:
        return QVariant();
    }
}

/*!
    Sets the document whose links the model holds to \a document.
*/
void QPdfLinkModel::setDocument(QPdfDocument *document) {
    if (d->document == document)
        return;
    QObject::disconnect(d->connection);
    d->document = document;
    if (document)
        d->connection = connect(document, &QPdfDocument::statusChanged, this, [this](QPdfDocument::Status status) {
            if (status == QPdfDocument::Status::Ready || status == QPdfDocument::Status::Null)
                update();
        });
    emit documentChanged();
    update();
}

/*!
    Sets the page whose links the model holds to \a page.
*/
void QPdfLinkModel::setPage(int page) {
    if (d->page == page)
        return;
    d->page = page;
    emit pageChanged(page);
    update();
}

/*!
    \fn void QPdfLinkModel::documentChanged()

    This signal is emitted when the document changes.
*/

/*!
    \fn void QPdfLinkModel::pageChanged(int page)

    This signal is emitted when the page changes to \a page.
*/

#include "moc_qpdflinkmodel.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
