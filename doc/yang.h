// MIT License - see LICENSE
//
// Overview page about Nt Yang for the NDoc documentation. This file holds only a documentation comment and is not part
// of the library.

/*!
    \page nt-yang.html
    \title Using Nt Yang
    \ingroup guides
    \brief Reading YANG modules, checking data against them, and converting it between JSON and XML.

    YANG (RFC 7950) is the language in which network devices describe their configuration, state and operations. A
    module such as \c ietf-interfaces says which nodes there are and what values they take. Nt Yang reads modules and
    works with the data that they describe. It needs only Nt Core, and Nt Netconf and Nt Restconf use it. It is part
    of Nt only; Qt has no counterpart. Link with \c Nt::Yang and include \c{<QtYang/QtYang>}.

    \section1 Loading modules

    A QYangContext holds the modules. Give it the folders where modules are, and name those that you need. What a
    module imports is loaded with it:

    \code
    QYangContext yang;
    yang.addSearchPath("/usr/share/yang/modules");
    if (!yang.loadModule("ietf-interfaces") || !yang.loadModule("iana-if-type"))
        qWarning() << yang.errorString();
    \endcode

    Files are called \c name.yang or \c name@revision.yang.

    \section1 Where to get modules

    \list
    \li From the device: QNetconfSchemaLoader downloads them over NETCONF. These fit the device exactly.
    \li From the maker of the device, who often publishes them with each release.
    \li The standard ones from the IETF and IEEE, for example at \c https://github.com/YangModels/yang.
    \endlist

    \section1 Data

    Data is a QJsonObject in the form of RFC 7951. Two rules surprise at first: a member at the top has the name of
    its module in front, and 64-bit and decimal numbers are strings, since JSON numbers cannot hold them exactly:

    \code
    const QJsonObject data{{"ietf-interfaces:interfaces", QJsonObject{{"interface", QJsonArray{
        QJsonObject{{"name", "eth0"}, {"type", "iana-if-type:ethernetCsmacd"}, {"enabled", true}}}}}}};
    \endcode

    \section1 Checking data

    \code
    const QList<QYangError> errors = yang.validate(data, QYangContext::ConfigOnly);
    for (const QYangError &error : errors)
        qWarning() << error.toString(); // the path of the node, and what is wrong with it
    \endcode

    \c ConfigOnly refuses state, which nobody can set. For an edit that has only some of the nodes, add
    \c PartialData, so that mandatory nodes may be missing.

    \section1 JSON and XML

    NETCONF has its data in XML. The context converts in both directions:

    \code
    QString error;
    const QByteArray xml = yang.toXml(data, QString(), &error);
    const QJsonObject json = yang.fromXml(xml, QString(), &error);
    \endcode

    The conversion needs the modules, since XML alone does not tell a number from a string, or a list with one entry
    from a container.

    \section1 Looking at the schema

    QYangContext::node() describes a node: whether it is a list or a leaf, its type and limits, its default and the
    description in the module. An application can build tables and forms from it for modules that it does not know.

    \code
    const QYangNode interface = yang.node("ietf-interfaces:interfaces/interface");
    for (const QYangNode &node : interface.dataChildren())
        qInfo() << node.name() << node.valueNames() << node.description();
    \endcode

    \section1 Limits

    Conditions written in XPath (\c must and \c when) and the targets of references are not checked; the device does
    that. QYangContext lists what else is left out.

    \sa QYangContext, QYangNode, QYangError, {Using Nt Netconf}, {Using Nt Restconf}
*/
