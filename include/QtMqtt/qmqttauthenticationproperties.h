// MIT License - see LICENSE
#pragma once

#include <QtCore/qmetatype.h>
#include <QtMqtt/qmqttconnectionproperties.h>

class QMqttAuthenticationProperties {
public:
    QMqttAuthenticationProperties() = default;

    QString authenticationMethod() const;
    void setAuthenticationMethod(const QString &method);

    QByteArray authenticationData() const;
    void setAuthenticationData(const QByteArray &adata);

    QString reason() const;
    void setReason(const QString &r);

    QMqttUserProperties userProperties() const;
    void setUserProperties(const QMqttUserProperties &user);

private:
    QString m_authenticationMethod;
    QByteArray m_authenticationData;
    QString m_reason;
    QMqttUserProperties m_userProperties;
};

Q_DECLARE_METATYPE(QMqttAuthenticationProperties)
