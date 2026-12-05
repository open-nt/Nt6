// MIT License - see LICENSE
#pragma once

#include <QtCore/qlist.h>
#include <QtCore/qobject.h>
#include <QtCore/qstring.h>
#include <QtPositioning/qgeolocation.h>
#include <QtPositioning/qgeoshape.h>

#include <memory>

class QGeoCodeReply : public QObject {
    Q_OBJECT

public:
    enum Error {
        NoError,
        EngineNotSetError,
        CommunicationError,
        ParseError,
        UnsupportedOptionError,
        CombinationError,
        UnknownError
    };
    Q_ENUM(Error)

    QGeoCodeReply(Error error, const QString &errorString, QObject *parent = nullptr);
    ~QGeoCodeReply() override;

    bool isFinished() const;
    Error error() const;
    QString errorString() const;
    QGeoShape viewport() const;
    QList<QGeoLocation> locations() const;
    qsizetype limit() const;
    qsizetype offset() const;
    virtual void abort();

signals:
    void finished();
    void aborted();
    void errorOccurred(QGeoCodeReply::Error error, const QString &errorString = QString());

protected:
    explicit QGeoCodeReply(QObject *parent = nullptr);
    void setError(Error error, const QString &errorString);
    void setFinished(bool finished);
    void setViewport(const QGeoShape &viewport);
    void addLocation(const QGeoLocation &location);
    void setLocations(const QList<QGeoLocation> &locations);
    void setLimit(qsizetype limit);
    void setOffset(qsizetype offset);

private:
    struct Data;
    std::unique_ptr<Data> d;
};
