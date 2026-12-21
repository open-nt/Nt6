// MIT License - see LICENSE
//
// Overview page about Nt ZeroConf for the NDoc documentation. This file holds only a documentation comment and is not
// part of the library.

/*!
    \page nt-zeroconf.html
    \title Using Nt ZeroConf
    \ingroup guides
    \brief Finding services on the local network, and publishing them, with DNS-SD.

    Nt ZeroConf finds services without anyone typing in an address. A host announces what it offers with DNS service
    discovery (DNS-SD, RFC 6763) over multicast DNS, and applications browse for a type of service: "_sip._udp" for
    SIP servers, "_http._tcp" for web interfaces, "_ipp._tcp" for printers, or a type of your own. Link with
    \c Nt::ZeroConf and include \c <QtZeroConf/QZeroConf>, or \c "qzeroconf.h".

    The classes have the API of the QtZeroConf library, so code that uses it compiles against Nt. The implementation
    is Nt's own and MIT licensed, and needs no \c libavahi-client.

    \section1 What It Needs

    On Linux the work is done by the Avahi daemon, which most desktop distributions run already. Nt ZeroConf talks
    to it over the system bus. On Debian and Ubuntu, install and start it with:

    \code
    sudo apt install avahi-daemon
    sudo systemctl enable --now avahi-daemon
    \endcode

    Without it, startBrowser() and startServicePublish() report an error(). In a container or a sandbox the
    application needs access to the system bus and to \c org.freedesktop.Avahi on it (for Flatpak,
    \c{--system-talk-name=org.freedesktop.Avahi}). A firewall has to let UDP port 5353 through.

    \section1 Finding a VoIP Server

    \code
    #include <QtZeroConf/QZeroConf>

    QZeroConf browser;
    QObject::connect(&browser, &QZeroConf::serviceAdded, [](const QZeroConfService &service) {
        qDebug() << "SIP server" << service->name() << "at" << service->ip() << service->port();
        qDebug() << "extras" << service->txt().value("transport");
    });
    QObject::connect(&browser, &QZeroConf::serviceRemoved, [](const QZeroConfService &service) {
        qDebug() << "gone:" << service->name();
    });
    QObject::connect(&browser, &QZeroConf::error, [](QZeroConf::error_t error) {
        qWarning() << "cannot browse:" << error;
    });
    browser.startBrowser("_sip._udp");
    \endcode

    The browser keeps running, so a server that is started later is reported too. An object browses for one type;
    use a second one for "_sip._tcp" or "_sips._tcp".

    serviceAdded() is emitted once for each network interface that reaches the service, so a computer with Ethernet
    and Wi-Fi on the same network sees it twice, with the same name() and a different interfaceIndex(). Compare the
    names to list a server once.

    \section1 Announcing a Server That Does Not

    A server is only found if it announces itself, and many SIP servers do not. If it runs on Linux, the Avahi
    daemon there can do it: put this in \c /etc/avahi/services/sip.service on the server.

    \code
    <?xml version="1.0" standalone='no'?>
    <!DOCTYPE service-group SYSTEM "avahi-service.dtd">
    <service-group>
      <name replace-wildcards="yes">VoIP on %h</name>
      <service>
        <type>_sip._udp</type>
        <port>5060</port>
        <txt-record>transport=udp</txt-record>
      </service>
    </service-group>
    \endcode

    \section1 Publishing a Service

    An application announces a server of its own with startServicePublish(). TXT records come first:

    \code
    QZeroConf publisher;
    QObject::connect(&publisher, &QZeroConf::servicePublished, [] { qDebug() << "published"; });
    QObject::connect(&publisher, &QZeroConf::serviceNameChanged, [](const QString &name) {
        qDebug() << "the name was taken; published as" << name;
    });
    publisher.addServiceTxtRecord("transport", "udp");
    publisher.startServicePublish("Control Room", "_sip._udp", "local", 5060);
    \endcode

    The service is withdrawn by stopServicePublish(), when the object is destroyed, and when the application ends for
    any reason. An object publishes one service.

    \section1 IPv4 and IPv6

    startBrowser() looks for IPv4 addresses. With \c QAbstractSocket::AnyIPProtocol it looks for both: serviceAdded()
    comes with the first address and serviceUpdated() with the second, and ip() is the last one that became known.

    \section1 Security

    Anyone on the local network can announce anything, under any name. Take what is found as a suggestion, and let
    the protocol that you connect with establish who is at the other end, with TLS for example.

    \section1 What Is Missing

    Only Linux is supported: the module is not built for Windows, macOS, Android, Zephyr or the web. There is no
    browsing for the types that exist on a network, for subtypes, or in domains other than the default one.

    \sa {Nt ZeroConf C++ Classes}, {Using Nt D-Bus}, {Using Nt Cast}
*/
