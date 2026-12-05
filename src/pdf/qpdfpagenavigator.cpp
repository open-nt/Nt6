// MIT License - see LICENSE
#include <QtPdf/qpdfpagenavigator.h>

#include "qpdfaccess_p.h"

#include <vector>

using namespace QtPdfPrivate;

/*!
    \class QPdfPageNavigator
    \brief The QPdfPageNavigator class navigates through a PDF document and keeps a history of the places it
    has been, like a web browser.
    \since 6.4

    jump() goes to a page and a place on it and adds that to the history; back() and forward() move through
    the history. update() changes the current place without adding to the history, as when the user scrolls.

    \code
    QPdfPageNavigator *navigator = view->pageNavigator();
    navigator->jump(12, QPointF(0, 0));
    navigator->jump(30, QPointF(0, 400));
    navigator->back();                    // page 12 again
    Q_ASSERT(navigator->forwardAvailable());
    \endcode

    \differences
    None.
    \enddifferences
*/

namespace {

QPdfLink makeLink(int page, const QPointF &location, qreal zoom) {
    Access::LinkData data;
    data.page = page;
    data.location = location;
    data.zoom = zoom;
    return Access::link(data);
}

} // namespace

struct QPdfPageNavigator::Data {
    std::vector<QPdfLink> history{makeLink(0, QPointF(), 1)};
    std::size_t current = 0;
};

/*!
    \fn QPdfPageNavigator::QPdfPageNavigator()

    Constructs a navigator without a parent.
*/

/*!
    Constructs a navigator with the given \a parent, at the top of the first page.
*/
QPdfPageNavigator::QPdfPageNavigator(QObject *parent) : QObject(parent), d(std::make_unique<Data>()) {}

/*!
    Destroys the navigator.
*/
QPdfPageNavigator::~QPdfPageNavigator() = default;

/*!
    Returns the page of the current place.
*/
int QPdfPageNavigator::currentPage() const { return d->history[d->current].page(); }

/*!
    Returns the current place on the current page, in points.
*/
QPointF QPdfPageNavigator::currentLocation() const { return d->history[d->current].location(); }

/*!
    Returns the zoom factor of the current place.
*/
qreal QPdfPageNavigator::currentZoom() const { return d->history[d->current].zoom(); }

/*!
    Returns the current place as a link.
*/
QPdfLink QPdfPageNavigator::currentLink() const { return d->history[d->current]; }

/*!
    Returns \c true if there is a place before the current one in the history.
*/
bool QPdfPageNavigator::backAvailable() const { return d->current > 0; }

/*!
    Returns \c true if there is a place after the current one in the history.
*/
bool QPdfPageNavigator::forwardAvailable() const { return d->current + 1 < d->history.size(); }

void QPdfPageNavigator::moveTo(int index, bool emitJumped) {
    const QPdfLink before = d->history[d->current];
    const bool backBefore = backAvailable();
    const bool forwardBefore = forwardAvailable();
    d->current = static_cast<std::size_t>(index);
    const QPdfLink &now = d->history[d->current];
    if (now.page() != before.page())
        emit currentPageChanged(now.page());
    if (now.location() != before.location())
        emit currentLocationChanged(now.location());
    if (!qFuzzyCompare(now.zoom() + 1, before.zoom() + 1))
        emit currentZoomChanged(now.zoom());
    if (backBefore != backAvailable())
        emit backAvailableChanged(backAvailable());
    if (forwardBefore != forwardAvailable())
        emit forwardAvailableChanged(forwardAvailable());
    if (emitJumped)
        emit jumped(now);
}

/*!
    Clears the history and goes to the top of the first page.
*/
void QPdfPageNavigator::clear() {
    const QPdfLink before = d->history[d->current];
    const bool backBefore = backAvailable();
    const bool forwardBefore = forwardAvailable();
    d->history.assign(1, makeLink(0, QPointF(), 1));
    d->current = 0;
    if (before.page() != 0)
        emit currentPageChanged(0);
    if (before.location() != QPointF())
        emit currentLocationChanged(QPointF());
    if (!qFuzzyCompare(before.zoom(), 1.0))
        emit currentZoomChanged(1);
    if (backBefore)
        emit backAvailableChanged(false);
    if (forwardBefore)
        emit forwardAvailableChanged(false);
}

/*!
    Goes to \a destination and adds it to the history, after the current place; the places that forward() would
    have gone to are dropped.
*/
// NOLINTNEXTLINE(performance-unnecessary-value-param): the signature of Qt takes the link by value.
void QPdfPageNavigator::jump(QPdfLink destination) {
    if (destination.page() < 0)
        return;
    d->history.resize(d->current + 1);
    d->history.push_back(destination);
    moveTo(static_cast<int>(d->history.size() - 1), true);
}

/*!
    \overload

    Goes to \a location on \a page, with the zoom factor \a zoom (0 keeps the current one), and adds it to the
    history.
*/
void QPdfPageNavigator::jump(int page, const QPointF &location, qreal zoom) {
    jump(makeLink(page, location, zoom > 0 ? zoom : currentZoom()));
}

/*!
    Changes the current place to \a location on \a page with the zoom factor \a zoom, without adding to the
    history.
*/
void QPdfPageNavigator::update(int page, const QPointF &location, qreal zoom) {
    if (page < 0)
        return;
    const QPdfLink before = d->history[d->current];
    d->history[d->current] = makeLink(page, location, zoom);
    if (page != before.page())
        emit currentPageChanged(page);
    if (location != before.location())
        emit currentLocationChanged(location);
    if (!qFuzzyCompare(zoom + 1, before.zoom() + 1))
        emit currentZoomChanged(zoom);
}

/*!
    Goes to the next place in the history, if there is one.
*/
void QPdfPageNavigator::forward() {
    if (forwardAvailable())
        moveTo(static_cast<int>(d->current + 1), true);
}

/*!
    Goes to the previous place in the history, if there is one.
*/
void QPdfPageNavigator::back() {
    if (backAvailable())
        moveTo(static_cast<int>(d->current - 1), true);
}

/*!
    \fn void QPdfPageNavigator::currentPageChanged(int page)

    This signal is emitted when the current page changes to \a page.
*/

/*!
    \fn void QPdfPageNavigator::currentLocationChanged(QPointF location)

    This signal is emitted when the current place changes to \a location.
*/

/*!
    \fn void QPdfPageNavigator::currentZoomChanged(qreal zoom)

    This signal is emitted when the current zoom factor changes to \a zoom.
*/

/*!
    \fn void QPdfPageNavigator::backAvailableChanged(bool available)

    This signal is emitted when backAvailable() changes to \a available.
*/

/*!
    \fn void QPdfPageNavigator::forwardAvailableChanged(bool available)

    This signal is emitted when forwardAvailable() changes to \a available.
*/

/*!
    \fn void QPdfPageNavigator::jumped(QPdfLink current)

    This signal is emitted after jump(), back() and forward(), with the new place \a current.
*/

#include "moc_qpdfpagenavigator.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
