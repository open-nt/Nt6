// MIT License - see LICENSE
#pragma once

#include <QtCore/qbytearray.h>
#include <QtCore/qflags.h>
#include <QtCore/qlist.h>
#include <QtCore/qstring.h>
#include <QtMqtt/qmqttglobal.h>

class QMqttConnection;

class QMqttStringPair {
public:
    QMqttStringPair() = default;
    QMqttStringPair(const QString &name, const QString &value);

    QString name() const;
    void setName(const QString &name);

    QString value() const;
    void setValue(const QString &value);

    friend bool operator==(const QMqttStringPair &a, const QMqttStringPair &b) noexcept {
        return a.m_name == b.m_name && a.m_value == b.m_value;
    }
    friend bool operator!=(const QMqttStringPair &a, const QMqttStringPair &b) noexcept { return !(a == b); }

private:
    QString m_name;
    QString m_value;
};

class QMqttUserProperties : public QList<QMqttStringPair> {
public:
    using QList<QMqttStringPair>::QList;
    QMqttUserProperties() = default;
};

class QMqttLastWillProperties {
public:
    QMqttLastWillProperties() = default;

    quint32 willDelayInterval() const;
    void setWillDelayInterval(quint32 delay);

    QMqtt::PayloadFormatIndicator payloadFormatIndicator() const;
    void setPayloadFormatIndicator(QMqtt::PayloadFormatIndicator p);

    quint32 messageExpiryInterval() const;
    void setMessageExpiryInterval(quint32 expiry);

    QString contentType() const;
    void setContentType(const QString &contentType);

    QString responseTopic() const;
    void setResponseTopic(const QString &response);

    QByteArray correlationData() const;
    void setCorrelationData(const QByteArray &correlation);

    QMqttUserProperties userProperties() const;
    void setUserProperties(const QMqttUserProperties &properties);

private:
    QString m_contentType;
    QString m_responseTopic;
    QByteArray m_correlationData;
    QMqttUserProperties m_userProperties;
    quint32 m_willDelayInterval = 0;
    quint32 m_messageExpiryInterval = 0;
    QMqtt::PayloadFormatIndicator m_payloadFormatIndicator = QMqtt::PayloadFormatIndicator::Unspecified;
};

class QMqttConnectionProperties {
public:
    QMqttConnectionProperties() = default;

    quint32 sessionExpiryInterval() const;
    void setSessionExpiryInterval(quint32 expiry);

    quint16 maximumReceive() const;
    void setMaximumReceive(quint16 maximumReceive);

    quint32 maximumPacketSize() const;
    void setMaximumPacketSize(quint32 packetSize);

    quint16 maximumTopicAlias() const;
    void setMaximumTopicAlias(quint16 alias);

    bool requestResponseInformation() const;
    void setRequestResponseInformation(bool response);

    bool requestProblemInformation() const;
    void setRequestProblemInformation(bool problem);

    QMqttUserProperties userProperties() const;
    void setUserProperties(const QMqttUserProperties &properties);

    QString authenticationMethod() const;
    void setAuthenticationMethod(const QString &authMethod);

    QByteArray authenticationData() const;
    void setAuthenticationData(const QByteArray &authData);

private:
    friend class QMqttConnection;
    friend class QMqttServerConnectionProperties;

    QString m_authenticationMethod;
    QByteArray m_authenticationData;
    QMqttUserProperties m_userProperties;
    quint32 m_sessionExpiryInterval = 0;
    quint32 m_maximumPacketSize = 268435455;
    quint16 m_maximumReceive = 65535;
    quint16 m_maximumTopicAlias = 0;
    bool m_requestResponseInformation = false;
    bool m_requestProblemInformation = true;
};

class QMqttServerConnectionProperties : public QMqttConnectionProperties {
public:
    enum ServerPropertyDetail : quint32 {
        None = 0x00000000,
        SessionExpiryInterval = 0x00000001,
        MaximumReceive = 0x00000002,
        MaximumQoS = 0x00000004,
        RetainAvailable = 0x00000008,
        MaximumPacketSize = 0x00000010,
        AssignedClientId = 0x00000020,
        MaximumTopicAlias = 0x00000040,
        ReasonString = 0x00000080,
        UserProperty = 0x00000100,
        WildCardSupported = 0x00000200,
        SubscriptionIdentifierSupport = 0x00000400,
        SharedSubscriptionSupport = 0x00000800,
        ServerKeepAlive = 0x00001000,
        ResponseInformation = 0x00002000,
        ServerReference = 0x00004000,
        AuthenticationMethod = 0x00008000,
        AuthenticationData = 0x00010000
    };
    Q_DECLARE_FLAGS(ServerPropertyDetails, ServerPropertyDetail)

    QMqttServerConnectionProperties();

    ServerPropertyDetails availableProperties() const;

    bool isValid() const;

    quint8 maximumQoS() const;
    bool retainAvailable() const;
    bool clientIdAssigned() const;
    QString reason() const;
    QMqtt::ReasonCode reasonCode() const;
    bool wildcardSupported() const;
    bool subscriptionIdentifierSupported() const;
    bool sharedSubscriptionSupported() const;
    quint16 serverKeepAlive() const;
    QString responseInformation() const;
    QString serverReference() const;

private:
    friend class QMqttConnection;

    ServerPropertyDetails m_details;
    QString m_reason;
    QString m_responseInformation;
    QString m_serverReference;
    QMqtt::ReasonCode m_reasonCode = QMqtt::ReasonCode::Success;
    quint16 m_serverKeepAlive = 0;
    quint8 m_maximumQoS = 2;
    bool m_valid = false;
    bool m_retainAvailable = true;
    bool m_wildcardSupported = true;
    bool m_subscriptionIdentifierSupported = true;
    bool m_sharedSubscriptionSupported = true;
};

Q_DECLARE_OPERATORS_FOR_FLAGS(QMqttServerConnectionProperties::ServerPropertyDetails)
