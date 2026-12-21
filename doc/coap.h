// MIT License - see LICENSE
//
// Overview page about Nt CoAP for the NDoc documentation. This file holds only a documentation comment and is not
// part of the library.

/*!
    \page nt-coap.html
    \title Using Nt CoAP
    \ingroup guides
    \brief Talking to constrained devices with the Constrained Application Protocol: requests, block-wise transfers,
    observation and discovery.

    CoAP (RFC 7252) is the web protocol of small devices: requests and responses with methods, URLs, options and
    payloads, as in HTTP, carried in UDP datagrams of a few bytes. Nt CoAP is its client. Link with \c Nt::Coap (or
    \c Qt6::Coap) and include \c{<QtCoap/QtCoap>}.

    \section1 Requests

    QCoapClient sends GET, PUT, POST and DELETE requests and returns a QCoapReply for each, which finishes once:

    \code
    auto *client = new QCoapClient(this);
    QCoapReply *reply = client->get(QUrl("coap://192.168.1.20/sensors/temperature"));
    connect(reply, &QCoapReply::finished, this, [](QCoapReply *reply) {
        if (reply->isSuccessful())
            qDebug() << "temperature" << reply->readAll();
        else
            qDebug() << "failed" << reply->errorReceived() << reply->responseCode();
        reply->deleteLater();
    });
    \endcode

    A QCoapRequest is non-confirmable unless it is made confirmable. A confirmable request is sent again, after
    two to three seconds and then twice as long each time, until the server acknowledges it or four retransmissions
    have gone; setAckTimeout(), setAckRandomFactor() and setMaximumRetransmitCount() change those numbers. A
    server that answers later, in a separate response, is acknowledged in turn. Options go with the request:

    \code
    QCoapRequest request(QUrl("coap://192.168.1.20/lights/1"), QCoapMessage::Type::Confirmable);
    request.addOption(QCoapOption(QCoapOption::ContentFormat, quint32(50))); // application/json
    client->put(request, R"({"on": true})");
    \endcode

    Payloads larger than 1024 bytes, or than the size given to QCoapClient::setBlockSize(), go to the server in
    Block1 blocks, and responses that come in Block2 blocks are put together before the reply finishes (RFC 7959).

    \section1 Observing a resource

    QCoapClient::observe() asks the server to send the state of a resource each time it changes (RFC 7641). The
    reply stays running and emits QCoapReply::notified() for each notification; older notifications that arrive
    late are dropped:

    \code
    QCoapReply *reply = client->observe(QUrl("coap://192.168.1.20/sensors/temperature"));
    connect(reply, &QCoapReply::notified, this, [](QCoapReply *, const QCoapMessage &message) {
        qDebug() << "now" << message.payload();
    });
    // later
    client->cancelObserve(reply);
    \endcode

    \section1 Discovering resources

    QCoapClient::discover() reads \c{/.well-known/core}, the CoRE Link Format list of a server's resources
    (RFC 6690), and returns them as QCoapResource values. Without a URL it asks every node of the "All CoAP Nodes"
    multicast group, and collects answers for the time set with setMaximumServerResponseDelay():

    \code
    QCoapResourceDiscoveryReply *reply = client->discover(QUrl("coap://192.168.1.20"));
    connect(reply, &QCoapResourceDiscoveryReply::discovered, this,
            [](QCoapResourceDiscoveryReply *, const QList<QCoapResource> &resources) {
        for (const QCoapResource &resource : resources)
            qDebug() << resource.path() << resource.resourceType() << resource.observable();
    });
    \endcode

    \section1 Limits

    Nt CoAP has no DTLS: \c coaps URLs and the secure modes of QtCoap::SecurityMode are refused. It is a client
    only, as Qt CoAP is.

    \sa QCoapClient, QCoapReply, QCoapRequest
*/
