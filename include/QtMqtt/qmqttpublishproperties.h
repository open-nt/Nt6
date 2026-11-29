// MIT License - see LICENSE
#pragma once

#include <QtCore/qbytearray.h>
#include <QtCore/qflags.h>
#include <QtCore/qlist.h>
#include <QtCore/qmetatype.h>
#include <QtCore/qstring.h>
#include <QtMqtt/qmqttconnectionproperties.h>
#include <QtMqtt/qmqttglobal.h>

class QMqttConnection;

class QMqttPublishProperties {
public:
    enum PublishPropertyDetail : quint32 {
        None = 0x00000000,
        PayloadFormatIndicator = 0x00000001,
        MessageExpiryInterval = 0x00000002,
        TopicAlias = 0x00000004,
        ResponseTopic = 0x00000008,
        CorrelationData = 0x00000010,
        UserProperty = 0x00000020,
        SubscriptionIdentifier = 0x00000040,
        ContentType = 0x00000080
    };
    Q_DECLARE_FLAGS(PublishPropertyDetails, PublishPropertyDetail)

    QMqttPublishProperties() = default;

    PublishPropertyDetails availableProperties() const;

    QMqtt::PayloadFormatIndicator payloadFormatIndicator() const;
    void setPayloadFormatIndicator(QMqtt::PayloadFormatIndicator indicator);

    quint32 messageExpiryInterval() const;
    void setMessageExpiryInterval(quint32 interval);

    quint16 topicAlias() const;
    void setTopicAlias(quint16 alias);

    QString responseTopic() const;
    void setResponseTopic(const QString &topic);

    QByteArray correlationData() const;
    void setCorrelationData(const QByteArray &correlation);

    QMqttUserProperties userProperties() const;
    void setUserProperties(const QMqttUserProperties &properties);

    QList<quint32> subscriptionIdentifiers() const;
    void setSubscriptionIdentifiers(const QList<quint32> &ids);

    QString contentType() const;
    void setContentType(const QString &type);

private:
    PublishPropertyDetails m_details;
    QString m_responseTopic;
    QString m_contentType;
    QByteArray m_correlationData;
    QMqttUserProperties m_userProperties;
    QList<quint32> m_subscriptionIdentifiers;
    quint32 m_messageExpiryInterval = 0;
    quint16 m_topicAlias = 0;
    QMqtt::PayloadFormatIndicator m_payloadFormatIndicator = QMqtt::PayloadFormatIndicator::Unspecified;
};

Q_DECLARE_OPERATORS_FOR_FLAGS(QMqttPublishProperties::PublishPropertyDetails)

class QMqttMessageStatusProperties {
public:
    QMqttMessageStatusProperties() = default;

    QMqtt::ReasonCode reasonCode() const;
    QString reason() const;
    QMqttUserProperties userProperties() const;

private:
    friend class QMqttConnection;

    QString m_reason;
    QMqttUserProperties m_userProperties;
    QMqtt::ReasonCode m_reasonCode = QMqtt::ReasonCode::Success;
};

Q_DECLARE_METATYPE(QMqttMessageStatusProperties)
