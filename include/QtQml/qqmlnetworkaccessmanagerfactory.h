// MIT License - see LICENSE
#pragma once

class QNetworkAccessManager;
class QObject;

class QQmlNetworkAccessManagerFactory {
public:
    virtual ~QQmlNetworkAccessManagerFactory();
    virtual QNetworkAccessManager *create(QObject *parent) = 0;
};
