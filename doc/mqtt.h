// MIT License - see LICENSE
//
// Overview page about Nt Mqtt for the NDoc documentation. This file holds only a documentation comment and is not
// part of the library.

/*!
    \page nt-mqtt.html
    \title Using Nt Mqtt
    \ingroup guides
    \brief Publishing and subscribing to an MQTT broker over MQTT 3.1.1 or 5, from a desktop or a Zephyr board.

    Nt Mqtt is the client of Qt MQTT. It needs only Nt Network, so it runs headless and on Zephyr,
    where it sends the telemetry of a device to a broker such as Mosquitto. Link with \c Nt::Mqtt
    (or \c Qt6::Mqtt).

    \section1 Connecting

    Set the host name of the broker and connect. The state goes to \c Connecting, and to
    \c Connected, with QMqttClient::connected(), when the broker accepts the client:

    \code
    QMqttClient client;
    client.setHostname(QStringLiteral("broker.local"));
    client.setPort(1883);
    client.setUsername(QStringLiteral("device1"));
    client.setPassword(QStringLiteral("secret"));
    client.setWillTopic(QStringLiteral("devices/device1/status"));  // published if the device disappears
    client.setWillMessage("offline");
    client.setWillRetain(true);
    QObject::connect(&client, &QMqttClient::errorChanged, [](QMqttClient::ClientError error) {
        qWarning() << "MQTT error" << error;
    });
    client.connectToHost();
    \endcode

    connectToHostEncrypted() connects with TLS instead, with a QSslConfiguration that holds the
    certificate of the broker's authority. A client of its own transport, such as a QLocalSocket,
    hands it over with setTransport().

    \section1 Publishing

    publish() sends a payload to a topic at QoS 0 (at most once), 1 (at least once) or 2 (exactly
    once). For QoS 1 and 2 it returns an identifier that messageSent() reports when the broker has
    taken the message:

    \code
    QObject::connect(&client, &QMqttClient::connected, [&client] {
        client.publish(QMqttTopicName(QStringLiteral("devices/device1/status")), "online", 1, true);
    });
    QTimer timer;
    QObject::connect(&timer, &QTimer::timeout, [&client] {
        const QByteArray reading = QByteArray::number(readTemperature(), 'f', 1);
        client.publish(QMqttTopicName(QStringLiteral("devices/device1/temperature")), reading, 0);
    });
    timer.start(10000);
    \endcode

    \section1 Subscribing

    subscribe() takes a topic filter, in which \c{+} matches one level and a final \c{#} any
    number, and returns a QMqttSubscription that emits each message whose topic matches:

    \code
    QMqttSubscription *commands =
        client.subscribe(QMqttTopicFilter(QStringLiteral("devices/device1/commands/#")), 1);
    QObject::connect(commands, &QMqttSubscription::messageReceived, [](const QMqttMessage &message) {
        qDebug() << message.topic().name() << message.payload();
    });
    \endcode

    \section1 MQTT 5

    Set the protocol version to \c MQTT_5_0 before connecting. The calls above work unchanged,
    and the properties of MQTT 5 come in classes of their own. QMqttConnectionProperties adds to
    CONNECT, for instance a session that the broker keeps for an hour after the device goes
    away; QMqttClient::serverConnectionProperties() then holds what the broker answered:

    \code
    client.setProtocolVersion(QMqttClient::MQTT_5_0);
    client.setCleanSession(false);
    QMqttConnectionProperties properties;
    properties.setSessionExpiryInterval(3600);
    properties.setMaximumTopicAlias(16);    // the broker may shorten the topics it sends
    client.setConnectionProperties(properties);
    QObject::connect(&client, &QMqttClient::connected, [&client] {
        const QMqttServerConnectionProperties server = client.serverConnectionProperties();
        qDebug() << "broker takes QoS up to" << server.maximumQoS();
    });
    \endcode

    QMqttPublishProperties travel with a message: a content type, user properties, a lifetime,
    and the response topic and correlation data of a request that expects an answer. A topic
    alias saves sending a long topic again and again:

    \code
    QMqttPublishProperties telemetry;
    telemetry.setTopicAlias(1);             // the first message sends the topic, later ones only the alias
    telemetry.setContentType(QStringLiteral("text/plain"));
    telemetry.setMessageExpiryInterval(60); // stale after a minute
    client.publish(QMqttTopicName(QStringLiteral("devices/device1/temperature")), telemetry, reading);
    \endcode

    A received message has its properties in QMqttMessage::publishProperties(). Each
    acknowledgement carries a reason code, in QMqttClient::messageStatusChanged() for a
    published message and in QMqttSubscription::reasonCode() for a subscription. When the broker
    refuses or ends the connection, QMqttServerConnectionProperties::reasonCode() says why.
    QMqttClient::authenticate() takes part in enhanced authentication, such as SCRAM; see
    QMqttAuthenticationProperties.

    \section1 On Zephyr

    Set \c CONFIG_NT_NETWORK and \c CONFIG_NT_MQTT, and \c CONFIG_NT_TLS for brokers on TLS. The
    client uses the TCP sockets of Zephyr's network stack, as on a desktop.

    \section1 What Is Missing

    The resending of messages that were in flight when a connection was lost, and a WebSocket
    transport of its own. In MQTT 5, the client cannot send a DISCONNECT with a reason code, and
    picks no topic aliases by itself.

    \sa {Nt Mqtt C++ Classes}, {Nt on Zephyr}
*/
