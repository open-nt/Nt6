// MIT License - see LICENSE
//
// QGeoCodeReply and QGeoRouteReply: the results of a request to a geocoding or routing engine.
#include <QtLocation/qgeocodereply.h>
#include <QtLocation/qgeoroutereply.h>

// ---------------------------------------------------------------------------------------------------------------
// QGeoCodeReply

struct QGeoCodeReply::Data {
    Error error = NoError;
    QString errorString;
    bool finished = false;
    QGeoShape viewport;
    QList<QGeoLocation> locations;
    qsizetype limit = -1;
    qsizetype offset = 0;
};

/*!
    \class QGeoCodeReply
    \inmodule NtLocation
    \brief The QGeoCodeReply class holds the result of a geocoding request.

    QGeoCodingManager::geocode() and QGeoCodingManager::reverseGeocode() return a reply at once;
    finished() is emitted when it has its locations(), or errorOccurred() when it failed. The reply
    belongs to the caller, who deletes it, usually with deleteLater() in a slot of finished().

    \code
    QGeoCodeReply *reply = manager->geocode(QStringLiteral("Brisbane City Hall"));
    connect(reply, &QGeoCodeReply::finished, this, [reply] {
        for (const QGeoLocation &location : reply->locations())
            qDebug() << location.coordinate() << location.address().text();
        reply->deleteLater();
    });
    \endcode

    \differences
    None.
    \enddifferences
*/

/*!
    \enum QGeoCodeReply::Error

    This enum describes why a geocoding request failed.

    \value NoError No error.
    \value EngineNotSetError The provider has no geocoding engine.
    \value CommunicationError The engine could not be reached.
    \value ParseError The answer of the engine could not be read.
    \value UnsupportedOptionError The request asked for something the engine does not support.
    \value CombinationError Combining the results of several engines failed.
    \value UnknownError Another error.
*/

/*!
    Constructs a reply that has already finished with \a error and \a errorString, with the given
    \a parent.
*/
QGeoCodeReply::QGeoCodeReply(Error error, const QString &errorString, QObject *parent)
    : QObject(parent), d(std::make_unique<Data>()) {
    d->error = error;
    d->errorString = errorString;
    d->finished = true;
}

/*!
    Constructs an unfinished reply with the given \a parent, for engines to fill.
*/
QGeoCodeReply::QGeoCodeReply(QObject *parent) : QObject(parent), d(std::make_unique<Data>()) {}

/*!
    Destroys the reply.
*/
QGeoCodeReply::~QGeoCodeReply() = default;

/*!
    Returns \c true once the reply has finished, with or without an error.
*/
bool QGeoCodeReply::isFinished() const { return d->finished; }

/*!
    Returns the error of the reply.
*/
QGeoCodeReply::Error QGeoCodeReply::error() const { return d->error; }

/*!
    Returns a description of the error.
*/
QString QGeoCodeReply::errorString() const { return d->errorString; }

/*!
    Returns the area that the locations cover.
*/
QGeoShape QGeoCodeReply::viewport() const { return d->viewport; }

/*!
    Returns the locations that were found.
*/
QList<QGeoLocation> QGeoCodeReply::locations() const { return d->locations; }

/*!
    Returns the most locations asked for, or -1 for no limit.
*/
qsizetype QGeoCodeReply::limit() const { return d->limit; }

/*!
    Returns the number of results that were skipped.
*/
qsizetype QGeoCodeReply::offset() const { return d->offset; }

/*!
    Cancels the request. The reply finishes without its locations and emits aborted().
*/
void QGeoCodeReply::abort() {
    if (d->finished)
        return;
    d->finished = true;
    emit aborted();
}

/*!
    Sets the error of the reply to \a error and \a errorString, and finishes it: errorOccurred() and
    then finished() are emitted.
*/
void QGeoCodeReply::setError(Error error, const QString &errorString) {
    d->error = error;
    d->errorString = errorString;
    d->finished = true;
    emit errorOccurred(error, errorString);
    emit finished();
}

/*!
    Sets whether the reply has finished to \a finished; finished() is emitted when it becomes \c true.
*/
void QGeoCodeReply::setFinished(bool finished) {
    const bool was = d->finished;
    d->finished = finished;
    if (finished && !was)
        emit this->finished();
}

/*!
    Sets the area that the locations cover to \a viewport.
*/
void QGeoCodeReply::setViewport(const QGeoShape &viewport) { d->viewport = viewport; }

/*!
    Appends \a location to the locations.
*/
void QGeoCodeReply::addLocation(const QGeoLocation &location) { d->locations.append(location); }

/*!
    Sets the locations to \a locations.
*/
void QGeoCodeReply::setLocations(const QList<QGeoLocation> &locations) { d->locations = locations; }

/*!
    Sets the most locations asked for to \a limit.
*/
void QGeoCodeReply::setLimit(qsizetype limit) { d->limit = limit; }

/*!
    Sets the number of results that were skipped to \a offset.
*/
void QGeoCodeReply::setOffset(qsizetype offset) { d->offset = offset; }

/*!
    \fn void QGeoCodeReply::finished()

    This signal is emitted when the reply has finished, with or without an error.
*/

/*!
    \fn void QGeoCodeReply::aborted()

    This signal is emitted when the reply was cancelled with abort().
*/

/*!
    \fn void QGeoCodeReply::errorOccurred(QGeoCodeReply::Error error, const QString &errorString)

    This signal is emitted when the request failed with \a error, described by \a errorString.
*/

// ---------------------------------------------------------------------------------------------------------------
// QGeoRouteReply

struct QGeoRouteReply::Data {
    Error error = NoError;
    QString errorString;
    bool finished = false;
    QGeoRouteRequest request;
    QList<QGeoRoute> routes;
};

/*!
    \class QGeoRouteReply
    \inmodule NtLocation
    \brief The QGeoRouteReply class holds the result of a routing request.

    QGeoRoutingManager::calculateRoute() returns a reply at once; finished() is emitted when it has
    its routes(), or errorOccurred() when it failed. The caller deletes the reply.

    \code
    QGeoRouteReply *reply = manager->calculateRoute(request);
    connect(reply, &QGeoRouteReply::finished, this, [this, reply] {
        if (reply->error() == QGeoRouteReply::NoError && !reply->routes().isEmpty())
            map->addRoute(reply->routes().first());
        reply->deleteLater();
    });
    \endcode

    \differences
    None.
    \enddifferences
*/

/*!
    \enum QGeoRouteReply::Error

    This enum describes why a routing request failed.

    \value NoError No error.
    \value EngineNotSetError The provider has no routing engine.
    \value CommunicationError The engine could not be reached.
    \value ParseError The answer of the engine could not be read.
    \value UnsupportedOptionError The request asked for something the engine does not support.
    \value UnknownError Another error.
*/

/*!
    Constructs a reply that has already finished with \a error and \a errorString, with the given
    \a parent.
*/
QGeoRouteReply::QGeoRouteReply(Error error, const QString &errorString, QObject *parent)
    : QObject(parent), d(std::make_unique<Data>()) {
    d->error = error;
    d->errorString = errorString;
    d->finished = true;
}

/*!
    Constructs an unfinished reply to \a request with the given \a parent, for engines to fill.
*/
QGeoRouteReply::QGeoRouteReply(const QGeoRouteRequest &request, QObject *parent)
    : QObject(parent), d(std::make_unique<Data>()) {
    d->request = request;
}

/*!
    Destroys the reply.
*/
QGeoRouteReply::~QGeoRouteReply() = default;

/*!
    Returns \c true once the reply has finished, with or without an error.
*/
bool QGeoRouteReply::isFinished() const { return d->finished; }

/*!
    Returns the error of the reply.
*/
QGeoRouteReply::Error QGeoRouteReply::error() const { return d->error; }

/*!
    Returns a description of the error.
*/
QString QGeoRouteReply::errorString() const { return d->errorString; }

/*!
    Returns the request that the reply answers.
*/
QGeoRouteRequest QGeoRouteReply::request() const { return d->request; }

/*!
    Returns the routes that were found: the best first, then the alternatives.
*/
QList<QGeoRoute> QGeoRouteReply::routes() const { return d->routes; }

/*!
    Cancels the request. The reply finishes without routes and emits aborted().
*/
void QGeoRouteReply::abort() {
    if (d->finished)
        return;
    d->finished = true;
    emit aborted();
}

/*!
    Sets the error of the reply to \a error and \a errorString, and finishes it: errorOccurred() and
    then finished() are emitted.
*/
void QGeoRouteReply::setError(Error error, const QString &errorString) {
    d->error = error;
    d->errorString = errorString;
    d->finished = true;
    emit errorOccurred(error, errorString);
    emit finished();
}

/*!
    Sets whether the reply has finished to \a finished; finished() is emitted when it becomes \c true.
*/
void QGeoRouteReply::setFinished(bool finished) {
    const bool was = d->finished;
    d->finished = finished;
    if (finished && !was)
        emit this->finished();
}

/*!
    Sets the routes to \a routes.
*/
void QGeoRouteReply::setRoutes(const QList<QGeoRoute> &routes) { d->routes = routes; }

/*!
    Appends \a routes to the routes.
*/
void QGeoRouteReply::addRoutes(const QList<QGeoRoute> &routes) { d->routes.append(routes); }

/*!
    \fn void QGeoRouteReply::finished()

    This signal is emitted when the reply has finished, with or without an error.
*/

/*!
    \fn void QGeoRouteReply::aborted()

    This signal is emitted when the reply was cancelled with abort().
*/

/*!
    \fn void QGeoRouteReply::errorOccurred(QGeoRouteReply::Error error, const QString &errorString)

    This signal is emitted when the request failed with \a error, described by \a errorString.
*/

#include "moc_qgeocodereply.cpp"  // NOLINT(bugprone-suspicious-include): generated by ntmoc
#include "moc_qgeoroutereply.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
