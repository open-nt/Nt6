// MIT License - see LICENSE
//
// Overview page about Nt Netconf for the NDoc documentation. This file holds only a documentation comment and is not
// part of the library.

/*!
    \page nt-netconf.html
    \title Using Nt Netconf
    \ingroup guides
    \brief Configuring switches, routers and other devices with NETCONF, from the first login to changes that undo
    themselves.

    NETCONF (RFC 6241) is the protocol that network devices with YANG models are configured with. A program logs in,
    usually over SSH, and then has a \e session, in which it reads and changes the configuration as XML. Nt Netconf is
    a client for it. It speaks NETCONF 1.0 and 1.1 and picks the newest that the device knows. It is part of Nt only;
    Qt has no counterpart.

    Many devices offer RESTCONF as well, which has the same data behind HTTPS:

    \table
    \header \li Use NETCONF when \li Use RESTCONF when
    \row \li several changes belong together, and are to be checked before they are used \li one request does one
             thing
    \row \li a change that cuts the device off has to undo itself \li the data should be JSON from the start
    \row \li nobody else may change the configuration in the meantime (locks) \li only HTTPS gets through to the
             device
    \endtable

    See \l{Using Nt Restconf} for the other one.

    \section1 Before you start

    You need the address of the device, a user on it, and NETCONF turned on, for which many devices have a setting.
    Try it in a terminal first:

    \code
    ssh -p 830 admin@switch.example -s netconf
    \endcode

    The device should answer with a \c hello message in XML. Press Ctrl+C to leave. This also stores the key of the
    host after asking you, which Nt Netconf cannot do. If it does not work here, it will not work in a program either.

    \section1 The first program

    Link with \c Nt::Netconf:

    \code
    find_package(Nt6 REQUIRED COMPONENTS Core Netconf)
    add_executable(readconfig main.cpp)
    target_link_libraries(readconfig PRIVATE Nt::Core Nt::Netconf)
    \endcode

    This program prints the configuration that the device uses:

    \code
    #include <QtCore/QCoreApplication>
    #include <QtCore/QDebug>
    #include <QtNetconf/QtNetconf>

    int main(int argc, char **argv) {
        QCoreApplication app(argc, argv);
        QNetconfClient client;
        client.setUserName("admin");
        QObject::connect(&client, &QNetconfClient::errorOccurred, &app, [&client] {
            qCritical() << client.errorString();
            QCoreApplication::exit(1);
        });
        QObject::connect(&client, &QNetconfClient::connected, &app, [&client] {
            QNetconfReply *reply = client.getConfig(QtNetconf::Datastore::Running);
            QObject::connect(reply, &QNetconfReply::finished, &client, [&client, reply] {
                if (reply->isSuccessful())
                    qInfo().noquote() << reply->data();
                else
                    qWarning() << reply->errorString();
                reply->deleteLater();
                client.close();
            });
        });
        QObject::connect(&client, &QNetconfClient::disconnected, &app, &QCoreApplication::quit);
        client.connectToHost("switch.example");
        return app.exec();
    }
    \endcode

    Everything follows this pattern. A function sends a request and returns a QNetconfReply at once; its signal
    QNetconfReply::finished() says that the answer is there. Nothing blocks, so it works the same way in a program
    with windows.

    \section1 Logging in

    \section2 With a key

    connectToHost() runs the \c ssh program of OpenSSH. Your keys, the agent and \c ~/.ssh/config apply as they do in
    a terminal, so there is nothing to set if the command above did not ask for a password. A service that has a key
    of its own names it:

    \code
    client.setSshArguments({"-i", "/etc/myapp/id_ed25519"});
    \endcode

    \section2 With a password

    \code
    client.setPassword(password);
    \endcode

    A key is the better choice where the device can have one: other programs of the same user can read the password
    while \c ssh runs. OpenSSH 8.4 or later is needed.

    \section2 The key of the host

    The device must be in the known hosts of the user. To accept a device that is seen for the first time, and still
    refuse one whose key has changed:

    \code
    client.setSshArguments({"-o", "StrictHostKeyChecking=accept-new"});
    \endcode

    Do not turn the check off: whoever stands between you and the device would get the password.

    \section2 With TLS

    NETCONF over TLS (RFC 7589) needs no \c ssh program, and is the way on Windows. Both sides have certificates, and
    the device tells who you are by yours:

    \code
    QFile keyFile("/etc/myapp/client.key");
    if (!keyFile.open(QIODevice::ReadOnly))
        return;
    QSslConfiguration tls = QSslConfiguration::defaultConfiguration();
    tls.addCaCertificates(QSslCertificate::fromPath("/etc/myapp/ca.pem"));
    tls.setLocalCertificate(QSslCertificate::fromPath("/etc/myapp/client.pem").value(0));
    tls.setPrivateKey(QSslKey(&keyFile, QSsl::Rsa));
    client.setSslConfiguration(tls);
    client.connectToHostEncrypted("switch.example");
    \endcode

    \section1 Reading

    QNetconfClient::getConfig() reads the configuration, and QNetconfClient::get() the configuration that is in use
    together with the state, such as counters. The whole of it can be long. A filter names the part that you want, as
    XML that the answer has to look like, or as an XPath expression if the device has the capability \c :xpath:

    \code
    client.get(QNetconfFilter("<interfaces xmlns=\"urn:ietf:params:xml:ns:yang:ietf-interfaces\">"
                              "<interface><name>eth0</name></interface></interfaces>"));

    if (client.hasCapability(":xpath"))
        client.get(QNetconfFilter::xpath("/if:interfaces/if:interface[if:enabled='false']",
                                         {{"if", "urn:ietf:params:xml:ns:yang:ietf-interfaces"}}));
    \endcode

    The namespace is part of the name of an element. A filter without it finds nothing, which is not an error.

    \section1 Changing

    A device holds up to three configurations, its \e datastores:

    \table
    \header \li Datastore \li Capability \li What it is
    \row \li \c Running \li always there \li What the device does now.
    \row \li \c Candidate \li \c :candidate \li A draft. Nothing happens until it is committed.
    \row \li \c Startup \li \c :startup \li What the device loads when it starts. Copy \c Running to it to keep a
             change.
    \endtable

    With a candidate, a change has these steps. Each is sent when the one before has succeeded:

    \code
    // Runs the steps one after the other, and calls done with the first error, or with an empty string.
    void run(QList<std::function<QNetconfReply *()>> steps, std::function<void(QString)> done) {
        if (steps.isEmpty())
            return done(QString());
        QNetconfReply *reply = steps.takeFirst()();
        QObject::connect(reply, &QNetconfReply::finished, reply, [=] {
            reply->deleteLater();
            if (reply->isSuccessful())
                run(steps, done);
            else
                done(reply->errorString());
        });
    }

    void describePort(QNetconfClient *client) {
        using QtNetconf::Datastore;
        const QByteArray config = "<interfaces xmlns=\"urn:ietf:params:xml:ns:yang:ietf-interfaces\"><interface>"
                                  "<name>eth0</name><description>camera</description></interface></interfaces>";
        run({[=] { return client->lock(Datastore::Candidate); },
             [=] { return client->editConfig(Datastore::Candidate, config); },
             [=] { return client->validate(Datastore::Candidate); },
             [=] { return client->commit(); },
             [=] { return client->unlock(Datastore::Candidate); }},
            [=](const QString &error) {
                if (!error.isEmpty()) {
                    qWarning() << error;
                    client->discardChanges();
                    client->unlock(Datastore::Candidate);
                }
            });
    }
    \endcode

    The lock keeps other clients from changing the candidate in between; without it, your commit would also commit
    what they have written so far. The device drops the lock when the session ends. \c validate() needs the capability
    \c :validate. On a device without a candidate, edit \c Running, and nothing else is needed.

    An edit is \e merged into what is there. To delete something, say so on its element:

    \code
    client.editConfig(QtNetconf::Datastore::Candidate,
                      "<interfaces xmlns=\"urn:ietf:params:xml:ns:yang:ietf-interfaces\""
                      " xmlns:nc=\"urn:ietf:params:xml:ns:netconf:base:1.0\">"
                      "<interface nc:operation=\"delete\"><name>vlan77</name></interface></interfaces>");
    \endcode

    \section1 Changes that undo themselves

    A wrong address or VLAN can cut you off from the device that you are configuring. With
    QNetconfClient::confirmedCommit() in place of \c commit(), the device goes back to the old configuration unless a
    \c commit() follows in time:

    \code
    client.confirmedCommit(120, "change-4711"); // undone after 120 seconds
    // Connect again, check that the device can still be reached, and then:
    client.commit("change-4711");
    \endcode

    The text is a token of your choice with which a new session can confirm the change. Without one the change is
    undone as soon as the session ends. The device needs the capability \c :confirmed-commit.

    \section1 JSON in place of XML

    Writing XML by hand is tedious and easy to get wrong. The device can hand out the YANG modules that describe its
    data, and with these a QYangContext turns JSON into XML and back, and finds mistakes before anything is sent:

    \code
    auto *yang = new QYangContext;
    yang->addSearchPath("/usr/share/yang/modules"); // standard modules that the device does not hand out
    auto *loader = new QNetconfSchemaLoader(client, yang, client);
    QObject::connect(loader, &QNetconfSchemaLoader::finished, client, [=](bool complete) {
        if (!complete) {
            qWarning() << loader->errorString();
            return;
        }
        const QJsonObject data{{"ietf-interfaces:interfaces", QJsonObject{{"interface", QJsonArray{
            QJsonObject{{"name", "eth0"}, {"description", "camera"}}}}}}};
        QString error;
        const QByteArray config = yang->toXml(data, QString(), &error);
        if (config.isEmpty())
            qWarning() << error;
        else
            client->editConfig(QtNetconf::Datastore::Candidate, config);
    });
    loader->load();
    \endcode

    \c load() without arguments gets every module that the device lists. In the other direction, read an answer with
    \c{yang->fromXml(reply->data())}. See \l{Using Nt Yang} for checking data, and for where to get modules.

    Many devices list only modules of their own and leave out the standard ones. Those must be in the search path. If
    \c fromXml() says that the module of a namespace is not loaded, load it with QYangContext::loadModule();
    \c iana-if-type, with the types of interfaces, is the usual one, since no other module imports it.

    \section1 Notifications

    After QNetconfClient::subscribe() the device tells about events as they happen:

    \code
    QObject::connect(client, &QNetconfClient::notificationReceived, client,
                     [](const QByteArray &event, const QDateTime &eventTime) { qInfo() << eventTime << event; });
    client->subscribe();
    \endcode

    Some devices do not answer other requests in a session that has a subscription. Use a second client for it to be
    safe.

    \section1 Other operations

    Devices have operations of their own, described as \c rpc in their YANG modules. QNetconfClient::rpc() sends any
    of them:

    \code
    client.rpc("<reboot xmlns=\"urn:example:ops\"><delay>60</delay></reboot>");
    \endcode

    \section1 When it does not work

    QNetconfClient::errorString() has the words of \c ssh or TLS, and QNetconfReply::errors() what the device said,
    with the path of the element that it did not like.
    QNetconfClient::messageSent() and QNetconfClient::messageReceived() give every message for a log.

    \table
    \header \li What you see \li What to do
    \row \li Host key verification failed \li Log in once with \c ssh as the same user; see \e{The key of the host}.
    \row \li Permission denied \li The user, the key or the password is wrong, or the user may not use NETCONF.
    \row \li Connection refused \li NETCONF is off, or on another port; some devices use port 22.
    \row \li \c lock-denied \li Somebody else holds the lock. The error's info has the number of the session.
    \row \li \c unknown-element or \c unknown-namespace \li The device does not have this node; read its modules, or
             check the namespace.
    \row \li \c access-denied \li The user may not do this.
    \row \li The answer is empty \li The filter matches nothing. Check its namespace.
    \row \li The change is gone after a restart \li The device has a \c Startup datastore; copy \c Running to it with
             QNetconfClient::copyConfig().
    \endtable

    \section1 Limits

    Nt Netconf is a client only. SSH needs the \c ssh program, and is not available on Windows. A device that calls
    the client (RFC 8071) can be served with QNetconfClient::connectToDevice() on a connection that you accept. The
    operations of RFC 8526 for the network management datastores have no functions of their own; send them with \c
    rpc().

    \sa QNetconfClient, QNetconfReply, QNetconfSchemaLoader, {Using Nt Yang}, {Using Nt Restconf}
*/
