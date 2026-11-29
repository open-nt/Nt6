// MIT License - see LICENSE
#pragma once

#include <QtMqtt/qmqttconnectionproperties.h>

class QMqttSubscriptionProperties {
public:
    QMqttSubscriptionProperties() = default;

    QMqttUserProperties userProperties() const;
    void setUserProperties(const QMqttUserProperties &user);

    quint32 subscriptionIdentifier() const;
    void setSubscriptionIdentifier(quint32 id);

    bool noLocal() const;
    void setNoLocal(bool noloc);

private:
    QMqttUserProperties m_userProperties;
    quint32 m_subscriptionIdentifier = 0;
    bool m_noLocal = false;
};

class QMqttUnsubscriptionProperties {
public:
    QMqttUnsubscriptionProperties() = default;

    QMqttUserProperties userProperties() const;
    void setUserProperties(const QMqttUserProperties &user);

private:
    QMqttUserProperties m_userProperties;
};
