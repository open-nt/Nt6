// MIT License - see LICENSE
#include <QtPdf/qpdfsearchmodel.h>

#include "qpdfaccess_p.h"

#include <QtCore/qpointer.h>
#include <QtPdf/qpdfdocument.h>

using namespace QtPdfPrivate;

/*!
    \class QPdfSearchModel
    \brief The QPdfSearchModel class searches the text of a PDF document and holds the places where it is found.
    \since 6.4

    Set a document and a search string; each row is then one place where the string was found, case
    insensitively, in the order of the pages:

    \code
    QPdfSearchModel search;
    search.setDocument(&document);
    search.setSearchString("invoice");
    for (int i = 0; i < search.count(); ++i) {
        const QPdfLink result = search.resultAtIndex(i);
        qDebug() << result.page() << result.contextBefore() << result.contextAfter();
    }
    \endcode

    QPdfView draws the results of its search model on the pages it shows.

    \differences
    The search runs at once, in the thread of the model, when the document or the search string changes.
    \enddifferences
*/

/*!
    \enum QPdfSearchModel::Role

    This enum lists the roles of the model.

    \value Page The page of the result.
    \value IndexOnPage The number of the result among the results on its page.
    \value Location The top left corner of the text that was found, in points.
    \value ContextBefore The text in front of the result.
    \value ContextAfter The text that was found and what follows it.
    \omitvalue NRoles
*/

namespace {

struct Result {
    int page = 0;
    int indexOnPage = 0;
    QPdfLink link;
};

QString context(const QString &text) {
    QString out = text;
    for (QChar &c : out) {
        if (c == QChar(u'\n') || c == QChar(u'\r') || c == QChar(u'\t'))
            c = QChar(u' ');
    }
    return out;
}

} // namespace

struct QPdfSearchModel::Data {
    QPointer<QPdfDocument> document;
    QMetaObject::Connection connection;
    QString searchString;
    std::vector<Result> results;
    Status status = Status::Null;
};

/*!
    Constructs an empty model with the given \a parent.
*/
QPdfSearchModel::QPdfSearchModel(QObject *parent) : QAbstractListModel(parent), d(std::make_unique<Data>()) {}

/*!
    Destroys the model.
*/
QPdfSearchModel::~QPdfSearchModel() = default;

void QPdfSearchModel::update() {
    const int before = count();
    const std::shared_ptr<DocumentData> data = Access::data(d->document);
    const auto setStatus = [this](Status status) {
        if (d->status == status)
            return;
        d->status = status;
        emit statusChanged(status);
    };
    if (data && !d->searchString.isEmpty())
        setStatus(Status::Searching);
    beginResetModel();
    d->results.clear();
    if (data && !d->searchString.isEmpty()) {
        const qsizetype length = d->searchString.size();
        for (int page = 0; page < data->file.pageCount(); ++page) {
            const std::shared_ptr<const PageText> text = data->text(page);
            int indexOnPage = 0;
            qsizetype from = 0;
            for (;;) {
                const qsizetype at = text->text.indexOf(d->searchString, from, Qt::CaseInsensitive);
                if (at < 0)
                    break;
                Access::LinkData link;
                link.page = page;
                link.rectangles = lineRectangles(*text, at, at + length);
                if (!link.rectangles.isEmpty())
                    link.location = link.rectangles.first().topLeft();
                const qsizetype contextStart = std::max<qsizetype>(0, at - 30);
                QString beforeText = context(text->text.mid(contextStart, at - contextStart));
                if (contextStart > 0) {
                    const qsizetype space = beforeText.indexOf(QChar(u' '));
                    if (space >= 0 && space + 1 < beforeText.size())
                        beforeText = beforeText.mid(space + 1);
                }
                link.contextBefore = beforeText;
                QString afterText = context(text->text.mid(at, length + 30));
                if (at + length + 30 < text->text.size()) {
                    const qsizetype space = afterText.lastIndexOf(QChar(u' '));
                    if (space >= length)
                        afterText = afterText.left(space);
                }
                link.contextAfter = afterText;
                Result result;
                result.page = page;
                result.indexOnPage = indexOnPage++;
                result.link = Access::link(link);
                d->results.push_back(result);
                from = at + length;
            }
        }
    }
    endResetModel();
    if (before != count())
        emit countChanged();
    setStatus(data && !d->searchString.isEmpty() ? Status::Finished : Status::Null);
}

/*!
    \enum QPdfSearchModel::Status

    This enum describes the state of the search.

    \value Null There is nothing to search: no document, or no search string.
    \value Searching The search is running.
    \value Finished The search has gone through every page.

    \since 6.12
*/

/*!
    Returns the state of the search. The search runs at once, so it is Searching only while the signals of a new
    search are emitted.

    \since 6.12
*/
QPdfSearchModel::Status QPdfSearchModel::status() const { return d->status; }

/*!
    Returns the results on \a page.
*/
QList<QPdfLink> QPdfSearchModel::resultsOnPage(int page) const {
    QList<QPdfLink> out;
    for (const Result &r : d->results) {
        if (r.page == page)
            out.append(r.link);
    }
    return out;
}

/*!
    Returns the result with the number \a index, or an invalid link.
*/
QPdfLink QPdfSearchModel::resultAtIndex(int index) const {
    if (index < 0 || static_cast<std::size_t>(index) >= d->results.size())
        return QPdfLink();
    return d->results[static_cast<std::size_t>(index)].link;
}

/*!
    Returns the document that is searched.
*/
QPdfDocument *QPdfSearchModel::document() const { return d->document; }

/*!
    Returns the text to find.
*/
QString QPdfSearchModel::searchString() const { return d->searchString; }

/*!
    Returns the number of results.

    \since 6.8
*/
int QPdfSearchModel::count() const { return static_cast<int>(d->results.size()); }

/*!
    \reimp
*/
QHash<int, QByteArray> QPdfSearchModel::roleNames() const {
    QHash<int, QByteArray> names;
    names.insert(static_cast<int>(Role::Page), "page");
    names.insert(static_cast<int>(Role::IndexOnPage), "indexOnPage");
    names.insert(static_cast<int>(Role::Location), "location");
    names.insert(static_cast<int>(Role::ContextBefore), "contextBefore");
    names.insert(static_cast<int>(Role::ContextAfter), "contextAfter");
    return names;
}

/*!
    \reimp
*/
int QPdfSearchModel::rowCount(const QModelIndex &parent) const { return parent.isValid() ? 0 : count(); }

/*!
    \reimp
*/
QVariant QPdfSearchModel::data(const QModelIndex &index, int role) const {
    if (!index.isValid() || index.row() < 0 || index.row() >= count())
        return QVariant();
    const Result &r = d->results[static_cast<std::size_t>(index.row())];
    switch (role) {
    case static_cast<int>(Role::Page):
        return r.page;
    case static_cast<int>(Role::IndexOnPage):
        return r.indexOnPage;
    case static_cast<int>(Role::Location):
        return r.link.location();
    case static_cast<int>(Role::ContextBefore):
        return r.link.contextBefore();
    case Qt::DisplayRole:
    case static_cast<int>(Role::ContextAfter):
        return r.link.contextAfter();
    default:
        return QVariant();
    }
}

/*!
    Sets the text to find to \a searchString, and searches the document.
*/
void QPdfSearchModel::setSearchString(const QString &searchString) {
    if (d->searchString == searchString)
        return;
    d->searchString = searchString;
    emit searchStringChanged();
    update();
}

/*!
    Sets the document that is searched to \a document.
*/
void QPdfSearchModel::setDocument(QPdfDocument *document) {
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
    \fn void QPdfSearchModel::documentChanged()

    This signal is emitted when the document changes.
*/

/*!
    \fn void QPdfSearchModel::searchStringChanged()

    This signal is emitted when the search string changes.
*/

/*!
    \fn void QPdfSearchModel::statusChanged(QPdfSearchModel::Status status)

    This signal is emitted when the state of the search changes to \a status.

    \since 6.12
*/

/*!
    \fn void QPdfSearchModel::countChanged()

    This signal is emitted when the number of results changes.

    \since 6.8
*/

#include "moc_qpdfsearchmodel.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
