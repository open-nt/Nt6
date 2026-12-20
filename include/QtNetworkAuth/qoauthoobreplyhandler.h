// MIT License - see LICENSE
#pragma once

#include <QtNetworkAuth/qabstractoauthreplyhandler.h>

class QOAuthOobReplyHandler : public QAbstractOAuthReplyHandler {
    Q_OBJECT

public:
    explicit QOAuthOobReplyHandler(QObject *parent = nullptr);
    ~QOAuthOobReplyHandler() override;

    QString callback() const override;

protected:
    void networkReplyFinished(QNetworkReply *reply) override;
};
