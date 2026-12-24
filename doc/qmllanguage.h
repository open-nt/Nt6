// MIT License - see LICENSE
//
// Overview page about QML in Nt for the NDoc documentation. This file holds only a
// documentation comment and is not part of the library.

/*!
    \page nt-qml-language.html
    \title Using Nt QML
    \ingroup guides
    \brief How to declare objects in QML documents, bind their properties, and give QML your C++ types.

    QML describes a tree of objects: their properties, the bindings that keep properties up to date, and
    what happens when signals arrive. Nt Qml reads QML documents and makes their objects with QQmlEngine
    and QQmlComponent, or with QQmlApplicationEngine for the main document of an application.

    \code
    find_package(Nt6 REQUIRED)
    add_executable(app main.cpp)
    target_link_libraries(app PRIVATE Nt::Qml)
    \endcode

    \section1 A Document

    \code
    import QtQml

    QtObject {
        id: root
        property int hour: 6
        property bool night: hour < 7 || hour > 21     // a binding: kept up to date
        signal alarm(string reason)
        onAlarm: (reason) => console.log("alarm:", reason)
        function later() { hour += 1 }
        property Timer clock: Timer { interval: 1000; repeat: true; running: true; onTriggered: root.later() }
        Component.onCompleted: console.log("ready")
    }
    \endcode

    A document imports modules, then declares one root object. Objects have an \c id, properties (their
    type's, and the ones they declare with \c property), signals, functions, enumerations, and child
    objects, which go to the default property of their parent. Properties are set to values or bound to
    expressions; \c on handlers run when signals arrive.

    \section1 Making the Objects

    QQmlComponent reads a document and makes its objects:

    \code
    QQmlEngine engine;
    engine.rootContext()->setContextProperty("greeting", QStringLiteral("hello"));
    QObject::connect(&engine, &QQmlEngine::quit, &app, &QCoreApplication::quit);

    QQmlComponent component(&engine);
    component.setData(document, QUrl(QStringLiteral("file:///home.qml")));
    QObject *home = component.create();
    if (!home) {
        qWarning().noquote() << component.errorString();
        return 1;
    }
    \endcode

    QQmlApplicationEngine loads the main document of an application, and quits it when the document calls
    \c{Qt.quit()}:

    \code
    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty("greeting", QStringLiteral("hello"));
    engine.load(QString::fromLocal8Bit(argv[1]));
    if (engine.rootObjects().isEmpty())
        return 1;
    return app.exec();
    \endcode

    \section1 Bindings

    A property set to an expression is bound to it: the expression is evaluated again whenever a
    property it read changes. That can be a C++ property with a NOTIFY signal, a property declared in QML,
    or a context property. Assigning a value from a script replaces the binding; \c{Qt.binding()} makes a
    new one. A binding that changes what it depends on is reported as a binding loop.

    Errors in bindings and handlers are warnings: QQmlEngine::warnings() reports them, with the file and
    line, and the application goes on.

    \section1 C++ Types

    qmlRegisterType() makes a QObject class a QML type of a module:

    \code
    qmlRegisterType<Thermostat>("Home", 1, 0, "Thermostat");
    \endcode

    Documents see its Q_PROPERTYs, signals, slots, Q_INVOKABLE methods and Q_ENUMs (as
    \c{Thermostat.SomeValue}). \c{Q_CLASSINFO("DefaultProperty", "name")} names the property that child
    objects go to; a QQmlListProperty property takes several. A class that inherits QQmlParserStatus is
    told when its component is complete. qmlRegisterSingletonType() and qmlRegisterSingletonInstance()
    make singletons, used by type name. qmlRegisterUncreatableType() makes a type that documents use but
    cannot make.

    Item models are used from scripts as in Qt. A QAbstractItemModel offers \c index(), \c parent(),
    \c rowCount(), \c data(), \c setData() and the other functions Qt makes invokable, and a QModelIndex is an
    object with \c row, \c column, \c parent, \c valid, \c model and \c internalId, which goes back to C++
    as it came. A QModelIndexList is an array of them:

    \code
    var fruit = tree.index(0, 0)
    console.log(tree.data(fruit), tree.rowCount(fruit), tree.index(1, 0, fruit).parent.row)
    \endcode

    The \c QML_ELEMENT macros compile but do nothing, as Nt has no build step that reads them: register
    the types with these functions instead.

    \section1 QML from C++

    A QQmlPropertyMap gives a document properties that C++ adds at run time, with bindings that follow them:

    \code
    QQmlPropertyMap settings;
    settings.insert("title", QStringLiteral("Report"));
    engine.rootContext()->setContextProperty("settings", &settings);
    \endcode

    QQmlExpression evaluates JavaScript in a context and the scope of an object, and can watch what it read
    (\l{QQmlExpression::setNotifyOnValueChanged()}{setNotifyOnValueChanged()}). A C++ property of type
    QQmlScriptString takes the binding written for it without evaluating it, for the object to evaluate later
    with a QQmlExpression. QQmlListReference reads and changes a list property from C++, and QJSPrimitiveValue
    computes with JavaScript primitives without an engine.

    \section1 Types Written in QML

    A file \c{Badge.qml} in the directory of a document is the type \c Badge there. \c{import "dir"}
    imports a directory of QML files, \c{import Module} a module from the import paths of the engine
    (QQmlEngine::addImportPath()), described by a \c qmldir file:

    \code
    module Widgets
    Panel 1.0 Panel.qml
    singleton Style 1.0 Style.qml
    \endcode

    \c{component Name: Type { }} declares an inline component, and \c{Component { }} a component that
    scripts make objects from with \c{createObject(parent, properties)}.

    \section1 The QtQml Module

    \c QtObject, \c Timer, \c Connections and \c Component, and the \c Qt object: \c{Qt.binding()},
    \c{Qt.callLater()}, \c{Qt.quit()}, \c{Qt.exit()}, \c{Qt.point()}, \c{Qt.size()}, \c{Qt.rect()},
    \c{Qt.formatDate()}, \c{Qt.formatTime()}, \c{Qt.formatDateTime()}, \c{Qt.createComponent()},
    \c{Qt.createQmlObject()}, \c{Qt.resolvedUrl()}, \c{Qt.md5()}, \c{Qt.btoa()}, \c{Qt.atob()},
    \c{Qt.platform.os} and \c{Qt.application}. The JavaScript of documents is that of \l{Using Nt Qml}.

    \section1 The QtCore Module

    \c{import QtCore} gives \c Settings, which keeps the properties declared on it in QSettings and reads
    them back when the document is loaded again, under its \c category, in the application's settings or
    in the INI file at its \c location; its \c value(), \c setValue() and \c sync() reach other keys.
    A changed property is written half a second later, and when the Settings goes:

    \code
    import QtCore
    import QtQuick

    Window {
        id: window
        width: 640; height: 480
        Settings {
            category: "window"
            property alias width: window.width
            property alias height: window.height
        }
    }
    \endcode

    \c StandardPaths gives QStandardPaths as URLs: \c{StandardPaths.writableLocation(StandardPaths.DocumentsLocation)},
    \c standardLocations(), \c locate(), \c locateAll(), \c findExecutable() and \c displayName().
    \c CameraPermission, \c MicrophonePermission, \c BluetoothPermission, \c LocationPermission,
    \c CalendarPermission and \c ContactsPermission have the \c status of QCoreApplication::checkPermission()
    (\c Qt.Granted, \c Qt.Denied or \c Qt.Undetermined) and \c request(). The module is part of Nt Qml
    (also \c Qt6::QmlCore).

    \section1 WorkerScript

    \c{import QtQml.WorkerScript} (or \c{import QtQuick}) gives \c WorkerScript, which runs a script file
    in a thread of its own, with a JavaScript engine of its own. Messages, values that JSON could hold, go to
    it with \c sendMessage() and come back through \c onMessage; \c ready is true once the script has run:

    \code
    WorkerScript {
        id: worker
        source: "sum.js"
        onMessage: (messageObject) => total = messageObject.total
        Component.onCompleted: sendMessage({ values: [1, 2, 3] })
    }
    \endcode

    \code
    // sum.js
    WorkerScript.onMessage = function (message) {
        WorkerScript.sendMessage({ total: message.values.reduce((a, b) => a + b, 0) })
    }
    \endcode

    The module is part of Nt Qml (also \c Qt6::QmlWorkerScript).

    \section1 XmlListModel

    \c{import QtQml.XmlListModel} gives a list model whose rows are the elements of an XML document that
    \c query, an absolute path of element names, selects. Each \c XmlListModelRole names a value of the rows:
    the text of an element below the row's element (\c elementName, a path such as \c{author/name}), or one of
    its attributes (\c attributeName); with no \c elementName, the row's element itself.

    \code
    import QtQuick
    import QtQml.XmlListModel

    ListView {
        width: 300; height: 400
        model: XmlListModel {
            source: "feed.xml"
            query: "/rss/channel/item"
            XmlListModelRole { name: "title"; elementName: "title" }
            XmlListModelRole { name: "thumbnail"; elementName: "media:thumbnail"; attributeName: "url" }
        }
        delegate: Text { text: title }
    }
    \endcode

    The document comes from \c source, a local file, a resource or an \c http or \c https URL, or from the text
    \c xml, which is used when both are set. \c status, \c progress, \c errorString(), \c count, \c get() and
    \c reload() are as in Qt. The model is part of Nt Qml (also \c Qt6::QmlXmlListModel). The document is parsed
    in the thread of the model, not in a thread of its own.

    \section1 The Network

    Scripts talk HTTP with \c XMLHttpRequest, as on the web. It goes through the engine's
    QQmlEngine::networkAccessManager(), which a QQmlNetworkAccessManagerFactory can supply, and a relative URL
    is resolved against the document of the script:

    \code
    function loadStations() {
        var xhr = new XMLHttpRequest()
        xhr.responseType = "json"
        xhr.onload = function() {
            if (xhr.status === 200)
                stations.model = xhr.response.stations
        }
        xhr.onerror = function() { console.warn("offline") }
        xhr.open("GET", "https://example.com/api/stations")
        xhr.timeout = 5000
        xhr.send()
    }
    \endcode

    \c open(), \c setRequestHeader(), \c send() with a string or an object (sent as JSON), \c abort(),
    \c getResponseHeader() and \c getAllResponseHeaders(); \c readyState and its constants, \c status,
    \c statusText, \c responseText, \c response (text, or parsed with \c{responseType = "json"}),
    \c responseURL and \c timeout; and the handlers \c onreadystatechange, \c onload, \c onerror,
    \c onabort, \c ontimeout, \c onprogress and \c onloadend. A request runs until it ends, also when no
    script holds it. \c qrc: URLs are read, and local files when the environment variable
    \c QML_XHR_ALLOW_FILE_READ is \c 1, as in Qt. There is no \c responseXML document (it is \c null) and no
    binary response types; \c open() with \c async set to \c false waits in a local event loop.

    Documents load from \c http and \c https URLs too, with QQmlComponent or \c{Qt.createComponent()}:
    they are fetched while the call waits, and relative URLs in them resolve against their own URL.

    \c{import QtNetwork} gives the \c NetworkInformation singleton, QNetworkInformation for documents:
    \c reachability, \c transportMedium, \c isBehindCaptivePortal, \c isMetered and \c backendName, with
    their enumerations in both forms (\c{NetworkInformation.Online} and
    \c{NetworkInformation.Reachability.Online}):

    \code
    import QtQuick
    import QtNetwork

    Text {
        text: NetworkInformation.reachability === NetworkInformation.Reachability.Online ? "Online" : "Offline"
    }
    \endcode

    These are part of Nt Qml (also \c Qt6::QmlNetwork), which links Nt Network.

    \section1 Not Yet Supported

    \c Binding, JavaScript files imported by documents, JavaScript modules (\c .mjs) and \c ListModel in a
    WorkerScript, the \c Settings of Qt.labs.settings, required properties being
    checked, translations, and the types in the folder of a document on the network (no \c qmldir is read
    there). Documents are interpreted, not compiled to C++. The visual
    types, \c Loader, \c Repeater and \c Behavior come with Nt Quick: see \l{Using Nt Quick}.

    The \c hello_qml example runs a document with a C++ type, a Timer and bindings.
*/
