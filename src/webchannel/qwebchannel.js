// MIT License - see LICENSE
//
// The JavaScript client of Nt WebChannel: the QObjects a QWebChannel publishes, as JavaScript objects. It speaks the
// protocol of Qt WebChannel, and offers the API of Qt's qwebchannel.js:
//
//     new QWebChannel(transport, function(channel) {
//         var backend = channel.objects.backend;
//         backend.valueChanged.connect(function() { console.log(backend.value); });
//         backend.compute(6, 7, function(result) { console.log(result); });
//     });
//
// The transport has send(text) and gets onmessage(message) set, called with each message, whose data is the text;
// a WebSocket is one. Written in ECMAScript 5, so it runs in old browsers and in QJSEngine.

"use strict";

var QWebChannelMessageTypes = {
    signal: 1,
    propertyUpdate: 2,
    init: 3,
    idle: 4,
    debug: 5,
    invokeMethod: 6,
    connectToSignal: 7,
    disconnectFromSignal: 8,
    setProperty: 9,
    response: 10
};

var QWebChannel = function(transport, initCallback) {
    if (typeof transport !== "object" || transport === null || typeof transport.send !== "function") {
        console.error("The QWebChannel expects a transport object with a send function and onmessage callback " +
                      "property. Given is: transport: " + typeof transport + ", transport.send: " +
                      (transport ? typeof transport.send : "undefined"));
        return;
    }

    var channel = this;
    this.transport = transport;
    this.objects = {};
    this.execCallbacks = {};
    this.execId = 0;

    // Sends a message, as JSON text.
    this.send = function(data) {
        if (typeof data !== "string")
            data = JSON.stringify(data);
        channel.transport.send(data);
    };

    this.transport.onmessage = function(message) {
        var data = message.data;
        if (typeof data === "string")
            data = JSON.parse(data);
        switch (data.type) {
        case QWebChannelMessageTypes.signal:
            channel.handleSignal(data);
            break;
        case QWebChannelMessageTypes.response:
            channel.handleResponse(data);
            break;
        case QWebChannelMessageTypes.propertyUpdate:
            channel.handlePropertyUpdate(data);
            break;
        default:
            console.error("invalid message received:", message.data);
            break;
        }
    };

    // Sends a message and, if `callback` is given, calls it with the data of the response.
    this.exec = function(data, callback) {
        if (!callback) {
            channel.send(data);
            return;
        }
        if (channel.execId === Number.MAX_SAFE_INTEGER || channel.execId === 9007199254740991)
            channel.execId = 0;
        if (data.hasOwnProperty("id")) {
            console.error("Cannot exec message with property id: " + JSON.stringify(data));
            return;
        }
        data.id = channel.execId++;
        channel.execCallbacks[data.id] = callback;
        channel.send(data);
    };

    this.handleSignal = function(message) {
        var object = channel.objects[message.object];
        if (object)
            object.signalEmitted(message.signal, message.args);
        else
            console.warn("Unhandled signal: " + message.object + "::" + message.signal);
    };

    this.handleResponse = function(message) {
        if (!message.hasOwnProperty("id")) {
            console.error("Invalid response message received: ", JSON.stringify(message));
            return;
        }
        var callback = channel.execCallbacks[message.id];
        delete channel.execCallbacks[message.id];
        if (callback)
            callback(message.data);
    };

    this.handlePropertyUpdate = function(message) {
        var updates = message.data || [];
        for (var i = 0; i < updates.length; ++i) {
            var data = updates[i];
            var object = channel.objects[data.object];
            if (object)
                object.propertyUpdate(data.signals, data.properties);
            else
                console.warn("Unhandled property update: " + data.object);
        }
        // Ready for the next batch.
        channel.exec({type: QWebChannelMessageTypes.idle});
    };

    // Prints `message` in the debug output of the program.
    this.debug = function(message) {
        channel.send({type: QWebChannelMessageTypes.debug, data: message});
    };

    channel.exec({type: QWebChannelMessageTypes.init}, function(data) {
        var objectName;
        for (objectName in data)
            new QObject(objectName, data[objectName], channel);
        // Properties may refer to objects that were made after them.
        for (objectName in channel.objects)
            channel.objects[objectName].unwrapProperties();
        if (initCallback)
            initCallback(channel);
        channel.exec({type: QWebChannelMessageTypes.idle});
    });
};

// A published QObject: its properties, methods, signals and enumerations.
function QObject(name, data, webChannel) {
    this.__id__ = name;
    webChannel.objects[name] = this;

    // Signal index -> the callbacks connected to it.
    this.__objectSignals__ = {};
    // Property index -> its last known value.
    this.__propertyCache__ = {};

    var object = this;

    // A value from the program with each QObject reference as the QObject; the first time an object comes, it is
    // made from the description that comes with it.
    this.unwrapQObject = function(response) {
        var i;
        if (response instanceof Array) {
            var list = new Array(response.length);
            for (i = 0; i < response.length; ++i)
                list[i] = object.unwrapQObject(response[i]);
            return list;
        }
        if (!(response instanceof Object))
            return response;
        if (!response["__QObject*__"] || response.id === undefined) {
            var plain = {};
            for (var key in response)
                plain[key] = object.unwrapQObject(response[key]);
            return plain;
        }
        var objectId = response.id;
        if (webChannel.objects[objectId])
            return webChannel.objects[objectId];
        if (!response.data) {
            console.error("Cannot unwrap unknown QObject " + objectId + " without data.");
            return undefined;
        }
        var qObject = new QObject(objectId, response.data, webChannel);
        qObject.destroyed.connect(function() {
            if (webChannel.objects[objectId] === qObject)
                delete webChannel.objects[objectId];
        });
        qObject.unwrapProperties();
        return qObject;
    };

    this.unwrapProperties = function() {
        for (var index in object.__propertyCache__)
            object.__propertyCache__[index] = object.unwrapQObject(object.__propertyCache__[index]);
    };

    function addSignal(signalData, isPropertyNotifySignal) {
        var signalName = signalData[0];
        var signalIndex = signalData[1];
        // A notify signal is also listed among the signals: the property's one stays.
        if (!isPropertyNotifySignal && object[signalName] !== undefined && object[signalName].__notify__)
            return;
        var isDestroyed = signalName === "destroyed" || signalName.indexOf("destroyed(") === 0;
        object[signalName] = {
            __notify__: isPropertyNotifySignal,
            connect: function(callback) {
                if (typeof callback !== "function") {
                    console.error("Bad callback given to connect to signal " + signalName);
                    return;
                }
                object.__objectSignals__[signalIndex] = object.__objectSignals__[signalIndex] || [];
                object.__objectSignals__[signalIndex].push(callback);
                // Notify signals come with the property updates, and destroyed() always comes.
                if (isPropertyNotifySignal || isDestroyed)
                    return;
                if (object.__objectSignals__[signalIndex].length === 1) {
                    webChannel.exec({
                        type: QWebChannelMessageTypes.connectToSignal,
                        object: object.__id__,
                        signal: signalIndex
                    });
                }
            },
            disconnect: function(callback) {
                if (typeof callback !== "function") {
                    console.error("Bad callback given to disconnect from signal " + signalName);
                    return;
                }
                var callbacks = object.__objectSignals__[signalIndex] || [];
                var at = callbacks.indexOf(callback);
                if (at === -1) {
                    console.error("Cannot find connection of signal " + signalName + " to " + callback.name);
                    return;
                }
                callbacks.splice(at, 1);
                if (callbacks.length === 0 && !isPropertyNotifySignal && !isDestroyed) {
                    webChannel.exec({
                        type: QWebChannelMessageTypes.disconnectFromSignal,
                        object: object.__id__,
                        signal: signalIndex
                    });
                }
            }
        };
    }

    function invokeSignalCallbacks(signalIndex, signalArgs) {
        var callbacks = object.__objectSignals__[signalIndex];
        if (!callbacks)
            return;
        // A copy: a callback may disconnect.
        callbacks = callbacks.slice();
        for (var i = 0; i < callbacks.length; ++i)
            callbacks[i].apply(callbacks[i], signalArgs || []);
    }

    this.propertyUpdate = function(signals, propertyMap) {
        var key;
        for (key in propertyMap)
            object.__propertyCache__[key] = object.unwrapQObject(propertyMap[key]);
        for (key in signals)
            invokeSignalCallbacks(key, object.unwrapQObject(signals[key]));
    };

    this.signalEmitted = function(signalIndex, signalArgs) {
        invokeSignalCallbacks(signalIndex, object.unwrapQObject(signalArgs));
    };

    // A QObject argument goes to the program as a reference.
    function toArgument(value) {
        if (value instanceof QObject && webChannel.objects[value.__id__] !== undefined)
            return {id: value.__id__};
        return value;
    }

    function addMethod(methodData) {
        var methodName = methodData[0];
        var methodIndex = methodData[1];
        // The call takes the arguments and, last, a function that gets the result. Without one, it returns a
        // promise of the result where promises exist.
        object[methodName] = function() {
            var args = [];
            var callback;
            for (var i = 0; i < arguments.length; ++i) {
                if (typeof arguments[i] === "function")
                    callback = arguments[i];
                else
                    args.push(toArgument(arguments[i]));
            }
            var promise;
            if (!callback && typeof Promise === "function") {
                promise = new Promise(function(resolve) {
                    callback = resolve;
                });
            }
            webChannel.exec({
                type: QWebChannelMessageTypes.invokeMethod,
                object: object.__id__,
                method: methodIndex,
                args: args
            }, function(response) {
                var result = object.unwrapQObject(response);
                if (callback)
                    callback(result);
            });
            return promise;
        };
    }

    function bindGetterSetter(propertyInfo) {
        var propertyIndex = propertyInfo[0];
        var propertyName = propertyInfo[1];
        var notifySignalData = propertyInfo[2];
        object.__propertyCache__[propertyIndex] = propertyInfo[3];
        if (notifySignalData && notifySignalData.length) {
            if (notifySignalData[0] === 1)
                notifySignalData[0] = propertyName + "Changed";
            addSignal(notifySignalData, true);
        }
        Object.defineProperty(object, propertyName, {
            configurable: true,
            enumerable: true,
            get: function() {
                return object.__propertyCache__[propertyIndex];
            },
            set: function(value) {
                if (value === undefined) {
                    console.warn("Property setter for " + propertyName + " called with undefined value!");
                    return;
                }
                object.__propertyCache__[propertyIndex] = value;
                webChannel.exec({
                    type: QWebChannelMessageTypes.setProperty,
                    object: object.__id__,
                    property: propertyIndex,
                    value: toArgument(value)
                });
            }
        });
    }

    var i;
    for (i = 0; i < (data.methods || []).length; ++i)
        addMethod(data.methods[i]);
    for (i = 0; i < (data.properties || []).length; ++i)
        bindGetterSetter(data.properties[i]);
    for (i = 0; i < (data.signals || []).length; ++i)
        addSignal(data.signals[i], false);
    for (var enumName in data.enums || {})
        object[enumName] = data.enums[enumName];
    // Every object can be told it is gone.
    if (object.destroyed === undefined)
        addSignal(["destroyed", -1], false);
}

if (typeof module === "object") {
    module.exports = {
        QWebChannel: QWebChannel
    };
}
