// MIT License - see LICENSE
//
// The QML engine of Nt Qml. A QML document is parsed into a tree (qjsparser_p.h), and a Creator builds the
// objects it declares: C++ types registered with qmlRegisterType(), or types written in QML files. What a
// QObject lacks in C++ but has in QML (declared properties, signals and functions, bindings, handlers) is
// kept in its ObjectData, and reached from scripts through hooks of the JavaScript runtime.
//
// A binding is a function that is called again whenever a property it read changes: a C++ property with a
// NOTIFY signal, a property declared in QML, or a context property.
#pragma once

#include <QtCore/qhash.h>
#include <QtCore/qpair.h>
#include <QtCore/qlist.h>
#include <QtCore/qpointer.h>
#include <QtCore/qset.h>
#include <QtCore/qstring.h>
#include <QtCore/qurl.h>
#include <QtQml/qqml.h>
#include <QtQml/qqmlcomponent.h>
#include <QtQml/qqmlcontext.h>
#include <QtQml/qqmlengine.h>
#include <QtQml/qqmlerror.h>
#include <QtQml/qqmlproperty.h>

#include "qjsparser_p.h"
#include "qjsruntime_p.h"

#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <vector>

namespace QtQmlPrivate {

using QtJSPrivate::Env;
using QtJSPrivate::Function;
using QtJSPrivate::Object;
using QtJSPrivate::ProgramData;
using QtJSPrivate::QmlObjectNode;
using QtJSPrivate::Runtime;
using QtJSPrivate::Value;
using QtJSPrivate::Values;

// A type that QML documents can use.
struct TypeInfo {
    QString module; // "QtQml"
    int major = 1;
    int minor = 0;
    QString name; // "Timer"
    const QMetaObject *metaObject = nullptr;
    std::function<QObject *()> create; // null for uncreatable types
    QString noCreationReason;
    bool singleton = false;
    std::function<QObject *(QQmlEngine *, QJSEngine *)> singletonFactory;
    QPointer<QObject> singletonInstance;
    QUrl url; // a type written in QML
};

class TypeRegistry {
public:
    static TypeRegistry &instance();
    void add(const TypeInfo &type);
    // The type `name` of `module`, or nullptr.
    const TypeInfo *find(const QString &module, const QString &name) const;
    bool hasModule(const QString &module) const;
    QList<TypeInfo> types;
    QStringList modules;
};

// A property declared in QML: "property int count: 3".
struct DeclaredProperty {
    QString name;
    QString type;
    Value value;
    bool readonly = false;
    bool required = false; // "required property": a view sets it from its model
    // An alias reads and writes another property, or is another object.
    bool alias = false;
    QPointer<QObject> aliasObject;
    QString aliasProperty;
};

struct Binding;

// Something a binding read, and is called again for when it changes.
struct Dependency {
    QMetaObject::Connection connection; // the NOTIFY signal of a C++ property
    QString key;                        // a declared or context property, in EngineData::dependents
};

struct Binding {
    QPointer<QObject> target;
    QString property;
    Function *function = nullptr;
    Value thisObject;
    QString location; // "file:line", for messages
    std::vector<Dependency> dependencies;
    bool evaluating = false;
    // A watcher (QQmlExpression) hands its value and its errors to C++ instead of writing a property.
    std::function<void(const Value &value)> sink;
    std::function<void(const Value &error)> errorSink;
};

// A handler of a signal declared in QML, or a function connected to it with connect().
struct Handler {
    Value thisObject;
    Function *function = nullptr;
    const QtJSPrivate::FunctionNode *node = nullptr; // a handler written as "onSignal: ..."
    std::shared_ptr<const ProgramData> program;
    Env *scope = nullptr;
};

class EngineData;

// Call before destroying `root`: runs the Component.onDestruction handlers of the objects in its tree of QObject
// children while they are all whole, then ends their bindings, which would otherwise see a tree that falls apart.
// Safe to call twice. The destructors of items, popups and windows call it, but by then the properties of the derived
// class of `root` are gone, so code that destroys objects made by QML calls it first.
void endObjects(QObject *root);

// Called with every engine as it is made, so that a module written in C++, such as Nt Quick, can add its hooks.
void addEngineInitializer(std::function<void(EngineData *)> initializer);

// Writes the field `field` of a C++ value of the meta-type `typeId`: "pixelSize" of a QFont, for
// "font.pixelSize: 12". Nt Qml knows the points, sizes and rectangles; other modules add their types.
using ValueTypeWriter = std::function<bool(Runtime *rt, QVariant *value, const QString &field, const Value &v)>;
void registerValueTypeWriter(int typeId, ValueTypeWriter writer);

// True if the type `mo` attaches objects (registered with qmlRegisterType() of a class that declares
// qmlAttachedProperties()).
bool hasAttached(const QMetaObject *mo);

// A type that takes properties it does not declare, as PropertyChanges takes those of its target. The creator
// hands it each binding whose name is not a property, signal or handler of its own: a constant value, or a
// function that it evaluates as a binding.
class CustomBindings {
public:
    virtual ~CustomBindings();
    virtual void setCustomBinding(const QString &name, const Value &constant, Function *function,
                                  const QString &location) = 0;
};

// Receives the writes that QML makes to a property ("Behavior on x"): bindings and assignments from scripts,
// in place of the property. A C++ write of the property is not intercepted.
// Behavior: told the property it is on, then given every value written to it in place of the write.
class PropertyInterceptor {
public:
    virtual ~PropertyInterceptor();
    virtual void setTarget(const QQmlProperty &property) = 0;
    virtual void intercept(const QVariant &value) = 0;
};

struct ObjectData {
    QPointer<QQmlContext> context;
    Env *scope = nullptr; // where its bindings and functions look names up
    std::vector<DeclaredProperty> properties;
    QHash<QString, QStringList> signalParameters; // signals declared in QML, with their parameter names
    QHash<QString, Function *> methods;           // functions declared in QML, and the functions of signals
    QHash<QString, std::vector<Handler>> handlers;
    QHash<QString, Binding *> bindings;
    QHash<QString, QHash<QString, int>> enums;
    QString defaultProperty; // declared in QML with "default property"
    std::vector<Handler> onCompleted;
    std::vector<Handler> onDestruction;
    std::vector<QMetaObject::Connection> connections; // handlers of C++ signals
    QMetaObject::Connection destroyedConnection;      // forgets this data when the object goes
    std::vector<Value> retained;                      // values the object keeps alive, such as custom bindings
    ~ObjectData();
    DeclaredProperty *property(const QString &name);
};

// A QML document: its source tree and where it came from.
struct Document {
    std::shared_ptr<const ProgramData> program;
    QUrl url;
};

class EngineData {
public:
    explicit EngineData(QQmlEngine *engine);
    ~EngineData();
    EngineData(const EngineData &) = delete;
    EngineData &operator=(const EngineData &) = delete;

    static EngineData *of(QQmlEngine *engine) { return engine ? engine->m_data.get() : nullptr; }
    static EngineData *of(const QObject *object);

    QQmlEngine *engine;
    Runtime *rt;
    QQmlContext *rootContext = nullptr;
    QStringList importPaths;
    QUrl baseUrl;
    bool outputWarnings = true;
    // The network access of QML (XMLHttpRequest, documents on the network): made by the factory, or a plain
    // QNetworkAccessManager, the first time it is needed.
    QQmlNetworkAccessManagerFactory *networkFactory = nullptr;
    QNetworkAccessManager *networkManager = nullptr;
    QHash<QString, std::shared_ptr<const ProgramData>> documents; // parsed documents, by URL
    // The image providers of addImageProvider(), by their ids in lower case; deleted with the engine data.
    std::map<QString, std::unique_ptr<QQmlImageProviderBase>> imageProviders;

    // Objects made by QML, and what they have in QML.
    QHash<QObject *, ObjectData *> objects;
    ObjectData *data(QObject *object, bool create);

    // The scope of a context in the runtime: its ids, context properties and context object.
    Object *contextScope(QQmlContext *context);
    Env *contextEnv(QQmlContext *context);
    void setContextEnv(QQmlContext *context, Env *env);
    // Set by Nt Quick: makes `parent` the visual parent of `object` when a script makes it with createObject().
    std::function<void(QObject *object, QObject *parent)> setVisualParent;
    QObject *singleton(const QString &module, const QString &name);
    // Creators at work, whose values are roots.
    QSet<Creator *> creators;
    // Singletons written in QML, one instance per engine, by URL.
    QHash<QString, QPointer<QObject>> singletons;

    // Records that the binding being evaluated read `key` (a declared or context property).
    void noteRead(const QString &key);
    // What a context has of its own, for its scope.
    static QObject *contextId(QQmlContext *context, const QString &name);
    static const QHash<QString, QVariant> &contextProperties(QQmlContext *context);
    // Mirrors declared properties into dynamic properties, and back.
    QObject *watcher = nullptr;
    bool mirroring = false;
    void mirror(QObject *object, const QString &name, const Value &value);
    bool m_tearingDown = false;

    // Properties declared in QML.
    bool getDeclared(QObject *object, const QString &name, Value *out);
    bool setDeclared(QObject *object, const QString &name, const Value &value, bool fromBinding);
    void declareProperty(QObject *object, const DeclaredProperty &property);
    void declareSignal(QObject *object, const QString &name, const QStringList &parameters);
    // Calls the handlers of the QML signal `name` of `object`.
    void emitDeclared(QObject *object, const QString &name, const Values &args);

    // Writes `value` to the property `name` of `object`, C++ or QML; `name` may be grouped ("anchors.fill").
    bool writeProperty(QObject *object, const QString &name, const Value &value, QString *error);
    Value readProperty(QObject *object, const QString &name);

    // Bindings.
    void setBinding(QObject *object, const QString &name, Binding *binding);
    void removeBinding(QObject *object, const QString &name);
    // Runs the Component.onDestruction handlers of `object`, once.
    void runDestruction(QObject *object);
    void removeBindings(QObject *object);
    // Takes the binding of a property away without deleting it, for a state that replaces it for a while;
    // restoreBinding() sets it again, deleteBinding() deletes one that was taken. The function stays alive
    // meanwhile.
    Binding *takeBinding(QObject *object, const QString &name);
    void restoreBinding(QObject *object, const QString &name, Binding *binding);
    void deleteBinding(Binding *binding);
    // Makes a binding of `function` for the property `name` of `object` (not yet set).
    Binding *newBinding(QObject *object, const QString &name, Function *function, const Value &thisObject,
                        const QString &location);
    Binding *bindingOf(QObject *object, const QString &name) const;

    // Watchers: the bindings of QQmlExpression, one per owner, which hand their values to C++. runWatcher()
    // evaluates one now; with `keep`, it is evaluated again whenever what it read changes.
    void setWatcher(QObject *owner, Function *function, const Value &thisObject, const QString &location,
                    std::function<void(const Value &)> sink, std::function<void(const Value &)> errorSink);
    bool hasWatcher(QObject *owner) const { return m_watchers.contains(owner); }
    void runWatcher(QObject *owner, bool keep);
    void removeWatcher(QObject *owner);
    // The scope in which QQmlExpression looks names up: those of `scope`, then those of `context`.
    Env *expressionScope(QQmlContext *context, QObject *scope);
    // The engine data of `engine` if it still exists, on the calling thread.
    static EngineData *live(const QQmlEngine *engine);
    // Bindings that read `key` of a QQmlPropertyMap are evaluated again, in every engine of the calling thread.
    static void propertyMapChanged(const QObject *map, const QString &key);

    // Interceptors of the writes that QML makes ("Behavior on x").
    void addInterceptor(QObject *object, const QString &name, PropertyInterceptor *interceptor);
    void removeInterceptor(PropertyInterceptor *interceptor);
    PropertyInterceptor *interceptor(QObject *object, const QString &name) const;
    void evaluate(Binding *binding);
    void changed(const QString &key);
    static QString key(const void *owner, const QString &name);
    // The key that bindings which translate a text depend on.
    static QString translationKey() { return QStringLiteral("\x01translation"); }

    // Handlers of C++ signals and of QML signals.
    bool connectHandler(QObject *object, const QString &signal, const Handler &handler, QString *error);
    void callHandler(const Handler &handler, const Values &args, const QStringList &names);

    void warn(const QQmlError &error);
    void warn(const QString &location, const QString &message);
    QString errorText(const Value &error);

    // Loading documents.
    std::shared_ptr<const ProgramData> load(const QUrl &url, QList<QQmlError> *errors);
    std::shared_ptr<const ProgramData> parse(const QByteArray &data, const QUrl &url, QList<QQmlError> *errors);
    QUrl resolve(const QUrl &base, const QUrl &relative) const;

private:
    void installHooks();
    void installQtObject();
    void markRoots(std::vector<QtJSPrivate::Cell *> *roots) const;

    std::vector<Binding *> m_capture; // the bindings being evaluated, innermost last
    QSet<Binding *> m_live;
    QHash<QString, QSet<Binding *>> m_dependents;
    QHash<QQmlContext *, Object *> m_contextScopes;
    QHash<QQmlContext *, Env *> m_contextEnvs;
    QHash<QQmlContext *, QMetaObject::Connection> m_contextGuards; // forget a context's scope when it goes
    std::vector<Function *> m_callLater;
    bool m_callLaterQueued = false;
    QSet<Binding *> m_parked; // bindings taken away by takeBinding()
    QHash<QPair<QObject *, QString>, PropertyInterceptor *> m_interceptors;
    QHash<QObject *, Binding *> m_watchers;
    void clearDependencies(Binding *binding);
};

struct Imports;

// Builds the objects of one component: creates them, then sets their bindings, and completes them.
class Creator {
public:
    Creator(QQmlEngine *engine, const Document &document);
    ~Creator();
    Creator(const Creator &) = delete;
    Creator &operator=(const Creator &) = delete;

    // Creates the object declared by `node` (the root of the document if null) in `context`.
    QObject *create(const QmlObjectNode *node, QQmlContext *context, const QVariantMap &initialProperties);
    // Sets the bindings and completes the objects created so far.
    void complete();

    QList<QQmlError> errors;
    // Cells the creator holds until it completes, which the engine marks as roots: the closures of bindings, and
    // the scope of each object it makes. An object made from a document of its own keeps the scope that document
    // gave it, so the scope of its declaration (where its handlers look names up) is held only here until the
    // handlers are installed.
    std::vector<QtJSPrivate::Cell *> keep;

private:
    struct TypeRef {
        const TypeInfo *cpp = nullptr;
        std::shared_ptr<const ProgramData> program; // a type written in QML
        QUrl url;
        const QmlObjectNode *inlineNode = nullptr; // an inline component of this document
        bool isComponent = false;                  // "Component { }"
    };
    struct Pending {
        QPointer<QObject> object;
        std::function<void()> apply;
    };

    TypeRef resolveType(const QString &name, int line);
    QObject *instantiate(const QmlObjectNode *node, QQmlContext *context, QObject *parent, QObject **root);
    Env *contextScopeEnv(QQmlContext *context, QObject *root);
    void applyMembers(QObject *object, const QmlObjectNode *node, QQmlContext *context, Env *scope, QObject *root);
    void applyBinding(QObject *object, const QtJSPrivate::QmlBinding *b, QQmlContext *context, Env *scope,
                      QObject *root);
    void resolveAlias(QObject *owner, const QString &name, QObject *target, const QString &property);
    void addToDefault(QObject *parent, QObject *child, int line);
    // Adds `child` to the list `name` of `parent`, or sets that property to it; follows an alias to its target.
    void addToProperty(QObject *parent, const QString &name, QObject *child, int line);
    // The name of the default property of `object`, or an empty string.
    QString defaultPropertyName(QObject *object) const;
    // True if the property `name` of `object` holds a Component: an object declared for it is then wrapped in
    // one, as the delegate of a Repeater is.
    bool takesComponent(QObject *object, const QString &name) const;
    // True if `node` makes a component by itself: a Component, or a type derived from QQmlComponent such as
    // DelegateChooser. Such an object is given to a property that holds a Component as it is, not wrapped.
    bool makesComponent(const QmlObjectNode *node);
    // Makes `node` the body of a new component made in `context`.
    QQmlComponent *implicitComponent(const QmlObjectNode *node, QQmlContext *context);
    bool applyAttached(QObject *object, const QtJSPrivate::QmlBinding *b, QQmlContext *context, Env *scope,
                       QObject *root);
    void applyOnAssignment(QObject *object, const QtJSPrivate::QmlBinding *b, QQmlContext *context, QObject *root);
    bool applyCustom(QObject *object, const QtJSPrivate::QmlBinding *b, Env *scope);
    void completeObjects();
    void collectCreated(std::vector<QPointer<QObject>> *out) const;
    void fail(int line, const QString &message);
    QString location(int line) const;

    QPointer<QQmlEngine> m_engine;
    EngineData *m_data;
    Document m_doc;
    std::shared_ptr<Imports> m_imports;
    Object *m_typeScope = nullptr;
    int m_depth = 0;
    std::vector<Pending> m_aliases;
    std::vector<Pending> m_values;
    std::vector<Pending> m_handlers;
    std::vector<Pending> m_pending;
    std::vector<Pending> m_initial;
    std::vector<QPointer<QObject>> m_created;
    std::vector<std::unique_ptr<Creator>> m_owned;
    std::deque<QtJSPrivate::QmlBinding> m_attachedBindings; // the bindings of attached objects, renamed
    bool m_completed = false;
    bool m_completeObjects = true;
};

// The QML type of an object, for messages.
QString typeName(const QObject *object);

} // namespace QtQmlPrivate
