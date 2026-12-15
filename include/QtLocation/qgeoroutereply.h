// MIT License - see LICENSE
#pragma once

#include <QtCore/qlist.h>
#include <QtCore/qobject.h>
#include <QtCore/qstring.h>
#include <QtLocation/qgeoroute.h>
#include <QtLocation/qgeorouterequest.h>

#include <memory>

class QGeoRouteReply : public QObject {
    Q_OBJECT

public:
    enum Error { NoError, EngineNotSetError, CommunicationError, ParseError, UnsupportedOptionError, UnknownError };
    Q_ENUM(Error)

    QGeoRouteReply(Error error, const QString &errorString, QObject *parent = nullptr);
    ~QGeoRouteReply() override;

    bool isFinished() const;
    Error error() const;
    QString errorString() const;
    QGeoRouteRequest request() const;
    QList<QGeoRoute> routes() const;
    virtual void abort();

signals:
    void finished();
    void aborted();
    void errorOccurred(QGeoRouteReply::Error error, const QString &errorString = QString());

protected:
    explicit QGeoRouteReply(const QGeoRouteRequest &request, QObject *parent = nullptr);
    void setError(Error error, const QString &errorString);
    void setFinished(bool finished);
    void setRoutes(const QList<QGeoRoute> &routes);
    void addRoutes(const QList<QGeoRoute> &routes);

private:
    struct Data;
    std::unique_ptr<Data> d;
};
