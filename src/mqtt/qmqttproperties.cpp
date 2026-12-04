// MIT License - see LICENSE
#include <QtMqtt/qmqttauthenticationproperties.h>
#include <QtMqtt/qmqttconnectionproperties.h>
#include <QtMqtt/qmqttpublishproperties.h>
#include <QtMqtt/qmqttsubscriptionproperties.h>

/*!
    \enum QMqtt::PayloadFormatIndicator
    \since 6.0

    The format of the payload of an MQTT 5 message or last will.

    \value Unspecified The payload is bytes of no stated format.
    \value UTF8Encoded The payload is UTF-8 text.
*/

/*!
    \enum QMqtt::ReasonCode
    \since 6.0

    The reason codes of MQTT 5, which the broker sends in its acknowledgements, in CONNACK, DISCONNECT and AUTH. A
    code below 0x80 means success, one of 0x80 or more failure.

    \value Success The operation succeeded.
    \value SubscriptionQoSLevel0 The subscription was granted at QoS 0.
    \value SubscriptionQoSLevel1 The subscription was granted at QoS 1.
    \value SubscriptionQoSLevel2 The subscription was granted at QoS 2.
    \value NoMatchingSubscriber The message was taken, but nobody subscribes to its topic.
    \value NoSubscriptionExisted There was no subscription to unsubscribe from.
    \value ContinueAuthentication The enhanced authentication continues.
    \value ReAuthenticate A re-authentication starts.
    \value UnspecifiedError The broker gives no reason.
    \value MalformedPacket A packet could not be parsed.
    \value ProtocolError A packet broke the protocol.
    \value ImplementationSpecificError The broker refused for a reason of its own.
    \value UnsupportedProtocolVersion The broker does not speak the protocol version.
    \value InvalidClientId The client identifier is not accepted.
    \value InvalidUserNameOrPassword The user name or password is not accepted.
    \value NotAuthorized The client is not authorized.
    \value ServerNotAvailable The broker is not available.
    \value ServerBusy The broker is busy.
    \value ClientBanned The client is banned.
    \value InvalidAuthenticationMethod The authentication method is not supported.
    \value InvalidTopicFilter The topic filter is not accepted.
    \value InvalidTopicName The topic name is not accepted.
    \value MessageIdInUse The packet identifier is already in use.
    \value MessageIdNotFound The packet identifier is not known.
    \value PacketTooLarge The packet is larger than the maximum packet size.
    \value QuotaExceeded A quota of the broker was exceeded.
    \value InvalidPayloadFormat The payload does not match its payload format indicator.
    \value RetainNotSupported The broker does not retain messages.
    \value QoSNotSupported The broker does not support the QoS.
    \value UseAnotherServer The client should use another broker, named by the server reference.
    \value ServerMoved The broker has moved, to the server reference.
    \value SharedSubscriptionsNotSupported The broker does not support shared subscriptions.
    \value ExceededConnectionRate The client connects too often.
    \value SubscriptionIdsNotSupported The broker does not support subscription identifiers.
    \value WildCardSubscriptionsNotSupported The broker does not support wildcards in topic filters.
*/

/*!
    \class QMqttStringPair
    \brief The QMqttStringPair class is a name and a value, the user property of MQTT 5.
    \since 6.0

    \differences
    Objects of this class are plain values, not implicitly shared.
    \enddifferences

    \sa QMqttUserProperties
*/

/*!
    Constructs a pair of \a name and \a value.
*/
QMqttStringPair::QMqttStringPair(const QString &name, const QString &value) : m_name(name), m_value(value) {}

/*!
    \fn QMqttStringPair::QMqttStringPair()

    Constructs a pair with an empty name and value.
*/

/*!
    Returns the name.
*/
QString QMqttStringPair::name() const { return m_name; }

/*!
    Sets the name to \a name.
*/
void QMqttStringPair::setName(const QString &name) { m_name = name; }

/*!
    Returns the value.
*/
QString QMqttStringPair::value() const { return m_value; }

/*!
    Sets the value to \a value.
*/
void QMqttStringPair::setValue(const QString &value) { m_value = value; }

/*!
    \class QMqttUserProperties
    \brief The QMqttUserProperties class is the list of user properties of an MQTT 5 packet.
    \since 6.0

    User properties are pairs of a name and a value that the application gives a meaning to. A name may come more
    than once, and the order is kept.

    \code
    QMqttUserProperties user;
    user.append(QMqttStringPair(QStringLiteral("unit"), QStringLiteral("celsius")));
    QMqttPublishProperties properties;
    properties.setUserProperties(user);
    client.publish(QMqttTopicName(QStringLiteral("sensors/t1")), properties, "21.5");
    \endcode

    \differences
    None: it is a QList of QMqttStringPair, as in Qt.
    \enddifferences
*/

/*!
    \fn QMqttUserProperties::QMqttUserProperties()

    Constructs an empty list.
*/

/*!
    \class QMqttLastWillProperties
    \brief The QMqttLastWillProperties class holds the MQTT 5 properties of the last will.
    \since 6.0

    QMqttClient::setLastWillProperties() sends them with the will of the next connection, when the protocol is
    \c MQTT_5_0.

    \differences
    Objects of this class are plain values, not implicitly shared.
    \enddifferences

    \sa QMqttClient::setWillTopic()
*/

/*!
    \fn QMqttLastWillProperties::QMqttLastWillProperties()

    Constructs empty properties.
*/

/*!
    Returns the delay, in seconds, between the loss of the connection and the publishing of the will; 0 by default.
*/
quint32 QMqttLastWillProperties::willDelayInterval() const { return m_willDelayInterval; }

/*!
    Sets the will delay interval to \a delay seconds.
*/
void QMqttLastWillProperties::setWillDelayInterval(quint32 delay) { m_willDelayInterval = delay; }

/*!
    Returns the format of the will message.
*/
QMqtt::PayloadFormatIndicator QMqttLastWillProperties::payloadFormatIndicator() const {
    return m_payloadFormatIndicator;
}

/*!
    Sets the format of the will message to \a p.
*/
void QMqttLastWillProperties::setPayloadFormatIndicator(QMqtt::PayloadFormatIndicator p) {
    m_payloadFormatIndicator = p;
}

/*!
    Returns the lifetime of the will message, in seconds; 0, the default, for no limit.
*/
quint32 QMqttLastWillProperties::messageExpiryInterval() const { return m_messageExpiryInterval; }

/*!
    Sets the lifetime of the will message to \a expiry seconds.
*/
void QMqttLastWillProperties::setMessageExpiryInterval(quint32 expiry) { m_messageExpiryInterval = expiry; }

/*!
    Returns the content type of the will message.
*/
QString QMqttLastWillProperties::contentType() const { return m_contentType; }

/*!
    Sets the content type of the will message to \a contentType, such as a MIME type.
*/
void QMqttLastWillProperties::setContentType(const QString &contentType) { m_contentType = contentType; }

/*!
    Returns the response topic of the will message.
*/
QString QMqttLastWillProperties::responseTopic() const { return m_responseTopic; }

/*!
    Sets the response topic of the will message to \a response.
*/
void QMqttLastWillProperties::setResponseTopic(const QString &response) { m_responseTopic = response; }

/*!
    Returns the correlation data of the will message.
*/
QByteArray QMqttLastWillProperties::correlationData() const { return m_correlationData; }

/*!
    Sets the correlation data of the will message to \a correlation.
*/
void QMqttLastWillProperties::setCorrelationData(const QByteArray &correlation) { m_correlationData = correlation; }

/*!
    Returns the user properties of the will message.
*/
QMqttUserProperties QMqttLastWillProperties::userProperties() const { return m_userProperties; }

/*!
    Sets the user properties of the will message to \a properties.
*/
void QMqttLastWillProperties::setUserProperties(const QMqttUserProperties &properties) {
    m_userProperties = properties;
}

/*!
    \class QMqttConnectionProperties
    \brief The QMqttConnectionProperties class holds the MQTT 5 properties that the client sends in CONNECT.
    \since 6.0

    Set them with QMqttClient::setConnectionProperties() before connecting with the protocol \c MQTT_5_0. A session
    that outlives the connection, for instance, needs a session expiry interval and no clean session:

    \code
    QMqttConnectionProperties properties;
    properties.setSessionExpiryInterval(3600);
    client.setProtocolVersion(QMqttClient::MQTT_5_0);
    client.setCleanSession(false);
    client.setConnectionProperties(properties);
    client.connectToHost();
    \endcode

    \differences
    Objects of this class are plain values, not implicitly shared.
    \enddifferences

    \sa QMqttServerConnectionProperties
*/

/*!
    \fn QMqttConnectionProperties::QMqttConnectionProperties()

    Constructs the default properties, which CONNECT leaves out.
*/

/*!
    Returns how long, in seconds, the broker keeps the session after the connection ends; 0, the default, ends it
    with the connection, and 0xFFFFFFFF keeps it for ever.
*/
quint32 QMqttConnectionProperties::sessionExpiryInterval() const { return m_sessionExpiryInterval; }

/*!
    Sets the session expiry interval to \a expiry seconds.
*/
void QMqttConnectionProperties::setSessionExpiryInterval(quint32 expiry) { m_sessionExpiryInterval = expiry; }

/*!
    Returns how many messages of QoS 1 and 2 the client takes at a time; 65535 by default.
*/
quint16 QMqttConnectionProperties::maximumReceive() const { return m_maximumReceive; }

/*!
    Sets the receive maximum to \a maximumReceive. 0 is not allowed and is ignored.
*/
void QMqttConnectionProperties::setMaximumReceive(quint16 maximumReceive) {
    if (maximumReceive != 0)
        m_maximumReceive = maximumReceive;
}

/*!
    Returns the size of the largest packet the client takes, in bytes; 268435455 by default, the largest of MQTT.
    The client drops the connection, with \c ProtocolViolation, when the broker sends a larger one.
*/
quint32 QMqttConnectionProperties::maximumPacketSize() const { return m_maximumPacketSize; }

/*!
    Sets the maximum packet size to \a packetSize bytes. 0 is not allowed and is ignored.
*/
void QMqttConnectionProperties::setMaximumPacketSize(quint32 packetSize) {
    if (packetSize != 0)
        m_maximumPacketSize = packetSize;
}

/*!
    Returns the highest topic alias the broker may use for the messages it sends to the client; 0, the default, for
    none. The client resolves them, so that QMqttMessage::topic() holds the full topic.
*/
quint16 QMqttConnectionProperties::maximumTopicAlias() const { return m_maximumTopicAlias; }

/*!
    Sets the topic alias maximum to \a alias.
*/
void QMqttConnectionProperties::setMaximumTopicAlias(quint16 alias) { m_maximumTopicAlias = alias; }

/*!
    Returns whether the client asks the broker for response information; \c false by default.

    \sa QMqttServerConnectionProperties::responseInformation()
*/
bool QMqttConnectionProperties::requestResponseInformation() const { return m_requestResponseInformation; }

/*!
    Sets whether the client asks for response information to \a response.
*/
void QMqttConnectionProperties::setRequestResponseInformation(bool response) {
    m_requestResponseInformation = response;
}

/*!
    Returns whether the broker may send reason strings and user properties on failures; \c true by default.
*/
bool QMqttConnectionProperties::requestProblemInformation() const { return m_requestProblemInformation; }

/*!
    Sets whether the broker may send problem information to \a problem.
*/
void QMqttConnectionProperties::setRequestProblemInformation(bool problem) { m_requestProblemInformation = problem; }

/*!
    Returns the user properties.
*/
QMqttUserProperties QMqttConnectionProperties::userProperties() const { return m_userProperties; }

/*!
    Sets the user properties to \a properties.
*/
void QMqttConnectionProperties::setUserProperties(const QMqttUserProperties &properties) {
    m_userProperties = properties;
}

/*!
    Returns the method of enhanced authentication, such as \c SCRAM-SHA-256; empty, the default, for none.

    \sa QMqttClient::authenticate()
*/
QString QMqttConnectionProperties::authenticationMethod() const { return m_authenticationMethod; }

/*!
    Sets the authentication method to \a authMethod.
*/
void QMqttConnectionProperties::setAuthenticationMethod(const QString &authMethod) {
    m_authenticationMethod = authMethod;
}

/*!
    Returns the first data of the enhanced authentication. It is sent only with an authentication method.
*/
QByteArray QMqttConnectionProperties::authenticationData() const { return m_authenticationData; }

/*!
    Sets the authentication data to \a authData.
*/
void QMqttConnectionProperties::setAuthenticationData(const QByteArray &authData) { m_authenticationData = authData; }

/*!
    \class QMqttServerConnectionProperties
    \brief The QMqttServerConnectionProperties class holds the MQTT 5 properties that the broker sent in CONNACK.
    \since 6.0

    QMqttClient::serverConnectionProperties() returns them once an MQTT 5 connection has been accepted or refused.
    They tell the limits of the broker, which QMqttClient::publish() follows, and an identifier it assigned. The
    getters of QMqttConnectionProperties return the broker's values: maximumReceive() is how many messages of QoS 1
    and 2 the client may have in flight, maximumTopicAlias() the highest alias the client may use, and
    maximumPacketSize() the largest packet the broker takes. A property the broker did not send has the default of
    the standard; availableProperties() says which it sent.

    \differences
    Objects of this class are plain values, not implicitly shared. A DISCONNECT from the broker also updates
    reasonCode(), reason() and serverReference().
    \enddifferences

    \sa QMqttConnectionProperties
*/

/*!
    \enum QMqttServerConnectionProperties::ServerPropertyDetail

    The properties that the broker sent.

    \value None None.
    \value SessionExpiryInterval The session expiry interval.
    \value MaximumReceive The receive maximum.
    \value MaximumQoS The maximum QoS.
    \value RetainAvailable Whether retained messages are available.
    \value MaximumPacketSize The maximum packet size.
    \value AssignedClientId An assigned client identifier.
    \value MaximumTopicAlias The topic alias maximum.
    \value ReasonString A reason string.
    \value UserProperty User properties.
    \value WildCardSupported Whether wildcards are supported.
    \value SubscriptionIdentifierSupport Whether subscription identifiers are supported.
    \value SharedSubscriptionSupport Whether shared subscriptions are supported.
    \value ServerKeepAlive The keep-alive of the broker.
    \value ResponseInformation Response information.
    \value ServerReference A server reference.
    \value AuthenticationMethod The authentication method.
    \value AuthenticationData Authentication data.
*/

/*!
    Constructs properties with the defaults of the standard, not yet valid.
*/
QMqttServerConnectionProperties::QMqttServerConnectionProperties() = default;

/*!
    Returns the properties that the broker sent.
*/
QMqttServerConnectionProperties::ServerPropertyDetails QMqttServerConnectionProperties::availableProperties() const {
    return m_details;
}

/*!
    Returns \c true if the broker accepted the connection.
*/
bool QMqttServerConnectionProperties::isValid() const { return m_valid; }

/*!
    Returns the highest QoS the broker takes; 2 unless it said otherwise.
*/
quint8 QMqttServerConnectionProperties::maximumQoS() const { return m_maximumQoS; }

/*!
    Returns whether the broker retains messages; \c true unless it said otherwise.
*/
bool QMqttServerConnectionProperties::retainAvailable() const { return m_retainAvailable; }

/*!
    Returns \c true if the broker assigned the client identifier, which QMqttClient::clientId() then holds.
*/
bool QMqttServerConnectionProperties::clientIdAssigned() const { return m_details.testFlag(AssignedClientId); }

/*!
    Returns the reason string of the broker, if any.
*/
QString QMqttServerConnectionProperties::reason() const { return m_reason; }

/*!
    Returns the reason code with which the broker accepted or refused the connection, or ended it.
*/
QMqtt::ReasonCode QMqttServerConnectionProperties::reasonCode() const { return m_reasonCode; }

/*!
    Returns whether the broker takes wildcards in topic filters; \c true unless it said otherwise.
*/
bool QMqttServerConnectionProperties::wildcardSupported() const { return m_wildcardSupported; }

/*!
    Returns whether the broker takes subscription identifiers; \c true unless it said otherwise.
*/
bool QMqttServerConnectionProperties::subscriptionIdentifierSupported() const {
    return m_subscriptionIdentifierSupported;
}

/*!
    Returns whether the broker takes shared subscriptions; \c true unless it said otherwise.
*/
bool QMqttServerConnectionProperties::sharedSubscriptionSupported() const { return m_sharedSubscriptionSupported; }

/*!
    Returns the keep-alive, in seconds, that the broker set in place of QMqttClient::keepAlive(), or 0 if it set none.
*/
quint16 QMqttServerConnectionProperties::serverKeepAlive() const { return m_serverKeepAlive; }

/*!
    Returns the response information, the base of response topics, if the client asked for it.

    \sa QMqttConnectionProperties::setRequestResponseInformation()
*/
QString QMqttServerConnectionProperties::responseInformation() const { return m_responseInformation; }

/*!
    Returns another broker that the client should use, with \c UseAnotherServer or \c ServerMoved.
*/
QString QMqttServerConnectionProperties::serverReference() const { return m_serverReference; }

/*!
    \class QMqttPublishProperties
    \brief The QMqttPublishProperties class holds the MQTT 5 properties of a published message.
    \since 6.0

    Pass them to the overload of QMqttClient::publish() that takes them; QMqttMessage::publishProperties() returns
    those of a received message. A request in the style of request and response names where to answer and what to
    send back:

    \code
    QMqttPublishProperties request;
    request.setResponseTopic(QStringLiteral("clients/board1/replies"));
    request.setCorrelationData("42");
    request.setContentType(QStringLiteral("application/json"));
    client.publish(QMqttTopicName(QStringLiteral("services/time")), request, "{}", 1);
    \endcode

    \differences
    Objects of this class are plain values, not implicitly shared.
    \enddifferences
*/

/*!
    \enum QMqttPublishProperties::PublishPropertyDetail

    The properties that were set.

    \value None None.
    \value PayloadFormatIndicator The payload format indicator.
    \value MessageExpiryInterval The message expiry interval.
    \value TopicAlias The topic alias.
    \value ResponseTopic The response topic.
    \value CorrelationData The correlation data.
    \value UserProperty User properties.
    \value SubscriptionIdentifier Subscription identifiers.
    \value ContentType The content type.
*/

/*!
    \fn QMqttPublishProperties::QMqttPublishProperties()

    Constructs empty properties.
*/

/*!
    Returns the properties that were set; only those are sent.
*/
QMqttPublishProperties::PublishPropertyDetails QMqttPublishProperties::availableProperties() const { return m_details; }

/*!
    Returns the format of the payload.
*/
QMqtt::PayloadFormatIndicator QMqttPublishProperties::payloadFormatIndicator() const {
    return m_payloadFormatIndicator;
}

/*!
    Sets the format of the payload to \a indicator.
*/
void QMqttPublishProperties::setPayloadFormatIndicator(QMqtt::PayloadFormatIndicator indicator) {
    m_payloadFormatIndicator = indicator;
    m_details |= PayloadFormatIndicator;
}

/*!
    Returns the lifetime of the message, in seconds. A received message carries what is left of it.
*/
quint32 QMqttPublishProperties::messageExpiryInterval() const { return m_messageExpiryInterval; }

/*!
    Sets the lifetime of the message to \a interval seconds.
*/
void QMqttPublishProperties::setMessageExpiryInterval(quint32 interval) {
    m_messageExpiryInterval = interval;
    m_details |= MessageExpiryInterval;
}

/*!
    Returns the topic alias; 0 for none.
*/
quint16 QMqttPublishProperties::topicAlias() const { return m_topicAlias; }

/*!
    Sets the topic alias to \a alias, which stands for the topic in later messages. 0 is not allowed and is ignored.

    \sa QMqttServerConnectionProperties
*/
void QMqttPublishProperties::setTopicAlias(quint16 alias) {
    if (alias == 0)
        return;
    m_topicAlias = alias;
    m_details |= TopicAlias;
}

/*!
    Returns the topic to which a response should be published.
*/
QString QMqttPublishProperties::responseTopic() const { return m_responseTopic; }

/*!
    Sets the response topic to \a topic.
*/
void QMqttPublishProperties::setResponseTopic(const QString &topic) {
    m_responseTopic = topic;
    m_details |= ResponseTopic;
}

/*!
    Returns the correlation data, which a response sends back to match it to its request.
*/
QByteArray QMqttPublishProperties::correlationData() const { return m_correlationData; }

/*!
    Sets the correlation data to \a correlation.
*/
void QMqttPublishProperties::setCorrelationData(const QByteArray &correlation) {
    m_correlationData = correlation;
    m_details |= CorrelationData;
}

/*!
    Returns the user properties.
*/
QMqttUserProperties QMqttPublishProperties::userProperties() const { return m_userProperties; }

/*!
    Sets the user properties to \a properties.
*/
void QMqttPublishProperties::setUserProperties(const QMqttUserProperties &properties) {
    m_userProperties = properties;
    m_details |= UserProperty;
}

/*!
    Returns the identifiers of the subscriptions that a received message matched.

    \sa QMqttSubscriptionProperties::setSubscriptionIdentifier()
*/
QList<quint32> QMqttPublishProperties::subscriptionIdentifiers() const { return m_subscriptionIdentifiers; }

/*!
    Sets the subscription identifiers to \a ids. Only a broker sends them; publish() leaves them out.
*/
void QMqttPublishProperties::setSubscriptionIdentifiers(const QList<quint32> &ids) {
    m_subscriptionIdentifiers = ids;
    m_details |= SubscriptionIdentifier;
}

/*!
    Returns the content type of the payload.
*/
QString QMqttPublishProperties::contentType() const { return m_contentType; }

/*!
    Sets the content type of the payload to \a type, such as a MIME type.
*/
void QMqttPublishProperties::setContentType(const QString &type) {
    m_contentType = type;
    m_details |= ContentType;
}

/*!
    \class QMqttMessageStatusProperties
    \brief The QMqttMessageStatusProperties class holds what the broker sent in an MQTT 5 acknowledgement.
    \since 6.0

    QMqttClient::messageStatusChanged() hands them over with each PUBACK, PUBREC and PUBCOMP.

    \differences
    Objects of this class are plain values, not implicitly shared.
    \enddifferences
*/

/*!
    \fn QMqttMessageStatusProperties::QMqttMessageStatusProperties()

    Constructs properties with the reason code \c Success.
*/

/*!
    Returns the reason code of the acknowledgement; \c Success for MQTT 3.1 and 3.1.1.
*/
QMqtt::ReasonCode QMqttMessageStatusProperties::reasonCode() const { return m_reasonCode; }

/*!
    Returns the reason string of the acknowledgement, if any.
*/
QString QMqttMessageStatusProperties::reason() const { return m_reason; }

/*!
    Returns the user properties of the acknowledgement.
*/
QMqttUserProperties QMqttMessageStatusProperties::userProperties() const { return m_userProperties; }

/*!
    \class QMqttSubscriptionProperties
    \brief The QMqttSubscriptionProperties class holds the MQTT 5 properties of a subscription.
    \since 6.0

    Pass them to the overload of QMqttClient::subscribe() that takes them.

    \differences
    Objects of this class are plain values, not implicitly shared. The retain handling and Retain As Published
    options of MQTT 5 are not available, as in Qt.
    \enddifferences
*/

/*!
    \fn QMqttSubscriptionProperties::QMqttSubscriptionProperties()

    Constructs empty properties.
*/

/*!
    Returns the user properties.
*/
QMqttUserProperties QMqttSubscriptionProperties::userProperties() const { return m_userProperties; }

/*!
    Sets the user properties to \a user.
*/
void QMqttSubscriptionProperties::setUserProperties(const QMqttUserProperties &user) { m_userProperties = user; }

/*!
    Returns the subscription identifier; 0 for none.
*/
quint32 QMqttSubscriptionProperties::subscriptionIdentifier() const { return m_subscriptionIdentifier; }

/*!
    Sets the subscription identifier to \a id, from 1 to 268435455, which the broker attaches to each message the
    subscription matches.

    \sa QMqttPublishProperties::subscriptionIdentifiers()
*/
void QMqttSubscriptionProperties::setSubscriptionIdentifier(quint32 id) { m_subscriptionIdentifier = id; }

/*!
    Returns whether the broker leaves out the client's own messages; \c false by default.
*/
bool QMqttSubscriptionProperties::noLocal() const { return m_noLocal; }

/*!
    Sets the No Local option to \a noloc: when it is \c true, the broker does not send the subscription the messages
    that the client itself published. It is not allowed on a shared subscription.
*/
void QMqttSubscriptionProperties::setNoLocal(bool noloc) { m_noLocal = noloc; }

/*!
    \class QMqttUnsubscriptionProperties
    \brief The QMqttUnsubscriptionProperties class holds the MQTT 5 properties of an unsubscription.
    \since 6.0

    \differences
    Objects of this class are plain values, not implicitly shared.
    \enddifferences

    \sa QMqttClient::unsubscribe()
*/

/*!
    \fn QMqttUnsubscriptionProperties::QMqttUnsubscriptionProperties()

    Constructs empty properties.
*/

/*!
    Returns the user properties.
*/
QMqttUserProperties QMqttUnsubscriptionProperties::userProperties() const { return m_userProperties; }

/*!
    Sets the user properties to \a user.
*/
void QMqttUnsubscriptionProperties::setUserProperties(const QMqttUserProperties &user) { m_userProperties = user; }

/*!
    \class QMqttAuthenticationProperties
    \brief The QMqttAuthenticationProperties class holds the properties of an MQTT 5 AUTH packet.
    \since 6.0

    Enhanced authentication is a challenge and response between client and broker, in a method that both know.
    The client names the method in QMqttConnectionProperties; each challenge of the broker arrives with
    QMqttClient::authenticationRequested(), and QMqttClient::authenticate() answers it:

    \code
    QMqttConnectionProperties properties;
    properties.setAuthenticationMethod(QStringLiteral("SCRAM-SHA-256"));
    properties.setAuthenticationData(scram.clientFirst());
    client.setConnectionProperties(properties);
    QObject::connect(&client, &QMqttClient::authenticationRequested,
                     [&](const QMqttAuthenticationProperties &challenge) {
                         QMqttAuthenticationProperties answer;
                         answer.setAuthenticationData(scram.respond(challenge.authenticationData()));
                         client.authenticate(answer);
                     });
    \endcode

    \differences
    Objects of this class are plain values, not implicitly shared.
    \enddifferences
*/

/*!
    \fn QMqttAuthenticationProperties::QMqttAuthenticationProperties()

    Constructs empty properties.
*/

/*!
    Returns the authentication method.
*/
QString QMqttAuthenticationProperties::authenticationMethod() const { return m_authenticationMethod; }

/*!
    Sets the authentication method to \a method. It must be the one of the connection.
*/
void QMqttAuthenticationProperties::setAuthenticationMethod(const QString &method) { m_authenticationMethod = method; }

/*!
    Returns the authentication data.
*/
QByteArray QMqttAuthenticationProperties::authenticationData() const { return m_authenticationData; }

/*!
    Sets the authentication data to \a adata.
*/
void QMqttAuthenticationProperties::setAuthenticationData(const QByteArray &adata) { m_authenticationData = adata; }

/*!
    Returns the reason string.
*/
QString QMqttAuthenticationProperties::reason() const { return m_reason; }

/*!
    Sets the reason string to \a r.
*/
void QMqttAuthenticationProperties::setReason(const QString &r) { m_reason = r; }

/*!
    Returns the user properties.
*/
QMqttUserProperties QMqttAuthenticationProperties::userProperties() const { return m_userProperties; }

/*!
    Sets the user properties to \a user.
*/
void QMqttAuthenticationProperties::setUserProperties(const QMqttUserProperties &user) { m_userProperties = user; }
