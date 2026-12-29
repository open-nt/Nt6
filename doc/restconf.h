// MIT License - see LICENSE
//
// Overview page about Nt Restconf for the NDoc documentation. This file holds only a documentation comment and is not
// part of the library.

/*!
    \page nt-restconf.html
    \title Using Nt Restconf
    \ingroup guides
    \brief Configuring switches, routers and other devices over HTTPS with RESTCONF: finding the resource, reading,
    changing, operations and notifications.

    A network device describes its configuration and state with YANG modules, such as \c ietf-interfaces. RESTCONF
    (RFC 8040) gives access to that data over HTTPS: each node has a URL, and the methods of HTTP read and change it.
    Nt Restconf is a client for it, on Nt Network, with the data as JSON (RFC 7951). It is part of Nt only; Qt has
    no counterpart. For changes that have to be checked, confirmed or locked first, see \l{Using Nt Netconf}.

    \section1 Before you start

    You need the address of the device, a user on it, and RESTCONF turned on, for which many devices have a setting.
    Try it in a terminal first:

    \code
    curl -u admin -H "Accept: application/yang-data+json" https://switch.example/restconf/data
    \endcode

    The device should answer with JSON. If \c curl complains about the certificate, see \e{The certificate of the
    device} below.

    \section1 The first program

    Link with \c Nt::Restconf:

    \code
    find_package(Nt6 REQUIRED COMPONENTS Core Restconf)
    add_executable(readports main.cpp)
    target_link_libraries(readports PRIVATE Nt::Core Nt::Restconf)
    \endcode

    This program prints the interfaces of the device:

    \code
    #include <QtCore/QCoreApplication>
    #include <QtCore/QDebug>
    #include <QtRestconf/QtRestconf>

    int main(int argc, char **argv) {
        QCoreApplication app(argc, argv);
        QRestconfClient client(QUrl("https://switch.example"));
        client.setCredentials("admin", qEnvironmentVariable("SWITCH_PASSWORD"));

        QRestconfReply *reply = client.get(QRestconfRequest("ietf-interfaces:interfaces"));
        QObject::connect(reply, &QRestconfReply::finished, &app, [reply] {
            if (reply->isSuccessful())
                qInfo() << reply->data();
            else
                qWarning() << reply->httpStatusCode() << reply->errorString();
            QCoreApplication::exit(reply->isSuccessful() ? 0 : 1);
        });
        return app.exec();
    }
    \endcode

    Everything follows this pattern. A function sends a request and returns a QRestconfReply at once; its signal
    QRestconfReply::finished() says that the answer is there. Nothing blocks. Delete a reply with \c deleteLater()
    when you are done with it; the client deletes those that are left.

    \section1 The certificate of the device

    Devices often have a certificate that no public authority signed. Trust the authority that did:

    \code
    QSslConfiguration tls = QSslConfiguration::defaultConfiguration();
    tls.addCaCertificates(QSslCertificate::fromPath("/etc/lab/ca.pem"));
    client->setSslConfiguration(tls);
    \endcode

    If the device made its certificate itself, get that certificate over a way you trust and add it like an authority.
    Do not turn the check off: whoever stands between you and the device would get the password.

    \section1 Finding the resource

    The path of a node is made of the names on the way to it, with the module in front of the first one. An entry of a
    list is named by its keys, for which QRestconfRequest::listEntry() writes the characters that a URL cannot have:

    \table
    \header \li Path \li What it is
    \row \li empty \li Everything
    \row \li \c ietf-interfaces:interfaces \li The interfaces
    \row \li \c ietf-interfaces:interfaces/interface=eth0 \li One interface
    \row \li \c ietf-interfaces:interfaces/interface=eth0/description \li Its description
    \endtable

    \code
    QRestconfRequest request("ietf-interfaces:interfaces/" + QRestconfRequest::listEntry("interface", {"ge-0/0/1"}));
    request.setContent(QtRestconf::Content::Config); // not the state
    request.setDepth(2);                             // not all levels below
    client->get(request);
    \endcode

    Requests go below \c /restconf. Some devices have their root elsewhere: call QRestconfClient::discover() first,
    and send the requests when its reply has finished.

    To see which nodes there are, read the YANG modules of the device, or read the whole of the data once.

    \section1 Changing

    \table
    \header \li Function \li What it does
    \row \li QRestconfClient::patch() \li Merges data into a resource that exists.
    \row \li QRestconfClient::put() \li Creates a resource, or replaces it with all it holds.
    \row \li QRestconfClient::post() \li Creates a resource inside another; fails if it exists.
    \row \li QRestconfClient::deleteResource() \li Deletes a resource.
    \endtable

    Use \c patch() unless you mean to drop what you do not mention. The data begins with the resource itself, and an
    entry of a list is in an array, though it is only one:

    \code
    const QRestconfRequest port("ietf-interfaces:interfaces/" + QRestconfRequest::listEntry("interface", {"eth0"}));
    QRestconfReply *reply = client->patch(port, QJsonObject{{"ietf-interfaces:interface", QJsonArray{
        QJsonObject{{"name", "eth0"}, {"description", "camera"}}}}});
    \endcode

    A change is in use as soon as the device has answered. Numbers of 64 bits and decimal numbers are strings in this
    JSON.

    To change a resource only if nobody else has since you read it, give QRestconfReply::entityTag() to
    QRestconfRequest::setIfMatch(). The request fails with the status 412 otherwise.

    \section2 Several changes at once

    A QRestconfYangPatch (RFC 8072) has several edits that the device carries out all together or not at all:

    \code
    QRestconfYangPatch patch;
    patch.remove("/interface=vlan77");
    patch.merge("/interface=eth0", {{"ietf-interfaces:interface", QJsonArray{
        QJsonObject{{"name", "eth0"}, {"enabled", true}}}}});
    client->patch(QRestconfRequest("ietf-interfaces:interfaces"), patch);
    \endcode

    Not every device has it. Those that do list \c urn:ietf:params:restconf:capability:yang-patch:1.0 among their
    capabilities:

    \code
    client->get(QRestconfRequest("ietf-restconf-monitoring:restconf-state/capabilities"));
    \endcode

    \section1 Checking data before it is sent

    With the YANG modules of the device, a QYangContext finds mistakes without asking the device:

    \code
    const QList<QYangError> errors = yang.validate(data, QYangContext::ConfigOnly | QYangContext::PartialData);
    \endcode

    \l{Using Nt Yang} says how to get and load modules.

    \section1 Devices that speak only XML

    RFC 8040 lets a device leave out JSON. The client then converts the data, for which it needs the modules. The rest
    of the program stays the same:

    \code
    client->setEncoding(QtRestconf::Encoding::Xml);
    client->setSchema(&yang); // must live as long as the client uses it
    \endcode

    \section1 Datastores

    Devices with the network management datastore architecture (RFC 8527) keep the configuration that was asked for
    apart from what is in use. Name the one that you mean:

    \code
    request.setDatastore("ietf-datastores:operational");
    \endcode

    \section1 Configuring a TSN switch

    QTsnConfiguration::toYang() of Nt Tsn writes a gate schedule for the IEEE 802.1Q modules, ready to be merged into
    the interfaces of a switch that supports them. QTsnConfiguration::interfaceName() must be the name of the port on
    the switch:

    \code
    client->patch(QRestconfRequest("ietf-interfaces:interfaces"), config.toYang());
    \endcode

    A merge keeps list entries that the new data does not mention, so gate entries of an older, longer schedule stay.
    Delete the port's \c admin-control-list first in that case.

    \section1 Operations

    QRestconfClient::invoke() calls a YANG \c rpc. QRestconfReply::output() has what it returns:

    \code
    QRestconfReply *reply = client->invoke("example-ops:reboot", {{"delay", 60}});
    \endcode

    \section1 Notifications

    QRestconfClient::subscribe() receives the notifications of an event stream as they happen:

    \code
    QRestconfEventStream *stream = client->subscribe("NETCONF");
    QObject::connect(stream, &QRestconfEventStream::notificationReceived, client,
                     [](const QJsonObject &notification, const QDateTime &eventTime) {
        qDebug() << eventTime << notification;
    });
    QObject::connect(stream, &QRestconfEventStream::finished, client, [stream] {
        qDebug() << "ended" << stream->errorString();
        stream->deleteLater();
    });
    \endcode

    \section1 When it does not work

    QRestconfReply::error() says what kind of failure it was, and QRestconfReply::errors() what the device said, with
    the path of the node that it did not like.

    \table
    \header \li What you see \li What to do
    \row \li \c TransportError \li There was no answer: the address, the certificate, or RESTCONF is off.
             QRestconfReply::networkError() says which.
    \row \li Status 401 \li The user or the password is wrong.
    \row \li Status 403 \li The user may not do this.
    \row \li Status 404 \li There is nothing at this path. It may be misspelled, or without its module, or the entry
             does not exist. If every path gives 404, call QRestconfClient::discover().
    \row \li Status 409 \li The resource exists already (\c post()), or somebody has locked the configuration.
    \row \li Status 406 or 415 \li The device has no JSON; see \e{Devices that speak only XML}.
    \row \li \c InvalidRequestError \li The data does not fit the modules, so it could not be converted to XML.
             Nothing was sent.
    \endtable

    \section1 Limits

    Nt Restconf is a client only. It does not check JSON data by itself; use a QYangContext for that, or leave it to
    the device.

    \sa QRestconfClient, QRestconfRequest, QRestconfReply, QRestconfYangPatch, QRestconfEventStream, {Using Nt Yang},
    {Using Nt Netconf}, {Using Nt Tsn}
*/
