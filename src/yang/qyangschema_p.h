// MIT License - see LICENSE
#pragma once

#include <QtCore/qhash.h>
#include <QtCore/qlist.h>
#include <QtCore/qregularexpression.h>
#include <QtCore/qstring.h>
#include <QtCore/qstringlist.h>

#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

// The schema of a set of YANG modules (RFC 7950): the statements as parsed, and the tree of nodes made from them.
namespace QtYangPrivate {

struct Unit;

struct Statement {
    QString keyword;
    QString argument;
    int line = 0;
    const Statement *parent = nullptr;
    const Unit *unit = nullptr;
    std::vector<std::unique_ptr<Statement>> children;

    const Statement *find(QLatin1String name) const;
    QString value(QLatin1String name) const;
    QStringList values(QLatin1String name) const;
};

// Parses the text of one module or submodule. Returns null and sets `error` if it is not YANG.
std::unique_ptr<Statement> parseStatements(const QString &text, QString *error);

// A module or a submodule.
struct Unit {
    QString name;
    QString module; // its own name, or that of the module a submodule belongs to
    QString prefix;
    QString namespaceUri;
    QString revision;
    QHash<QString, QString> imports; // module names by prefix
    QStringList includes;
    std::unique_ptr<Statement> root;
};

// An integer, or a decimal64 times ten to the power of its fraction digits. It holds all of int64 and uint64.
struct Number {
    bool negative = false;
    quint64 magnitude = 0;
    friend bool operator<(const Number &a, const Number &b) {
        if (a.negative != b.negative)
            return a.negative;
        return a.negative ? a.magnitude > b.magnitude : a.magnitude < b.magnitude;
    }
};
bool parseNumber(const QString &text, int fractionDigits, Number *number);

using Ranges = QList<std::pair<Number, Number>>;

enum class Base {
    Binary,
    Bits,
    Boolean,
    Decimal64,
    Empty,
    Enumeration,
    IdentityRef,
    InstanceIdentifier,
    Int8,
    Int16,
    Int32,
    Int64,
    Uint8,
    Uint16,
    Uint32,
    Uint64,
    LeafRef,
    String,
    Union
};

struct Pattern {
    QRegularExpression expression;
    QString text;
    bool invert = false;
};

struct Type {
    Base base = Base::String;
    int fractionDigits = 0;
    QList<Ranges> ranges; // of numbers, or of lengths: a value must be in each
    QList<Pattern> patterns;
    QStringList names;                                // of an enumeration or of bits
    QStringList identities;                           // the bases of an identityref, as "module:name"
    std::vector<std::shared_ptr<const Type>> members; // of a union
    QString path;                                     // of a leafref
    QString defaultValue;                             // of a typedef; null without one
    QString units;                                    // of a typedef
    const Unit *unit = nullptr;                       // whose prefixes `path` uses
};

enum class Kind {
    Root,
    Container,
    List,
    Leaf,
    LeafList,
    Choice,
    Case,
    AnyData,
    AnyXml,
    Rpc,
    Input,
    Output,
    Notification
};

struct Node {
    Kind kind = Kind::Root;
    QString name;
    QString module;
    Node *parent = nullptr;
    std::vector<std::unique_ptr<Node>> children;
    std::shared_ptr<const Type> type;
    QString description;
    QString units;
    QStringList defaults;
    QStringList keys;
    QList<QStringList> uniques;
    std::optional<bool> ownConfig;
    bool config = true;
    bool mandatory = false;
    bool presence = false;
    bool conditional = false; // it has a "when", which is not evaluated
    quint64 minimum = 0;
    quint64 maximum = 0; // 0: unbounded

    // The data node `name` below this one, through choices and cases; of any module if `module` is empty.
    const Node *dataChild(const QString &module, const QString &name) const;
    // The schema node, choices and cases included.
    Node *schemaChild(const QString &module, const QString &name) const;
    const Node *dataParent() const;
    // The data nodes below this one in the order of the schema.
    void appendDataChildren(QList<const Node *> *nodes) const;
};

struct Schema {
    std::map<QString, std::unique_ptr<Unit>> units;
    QStringList searchPaths;
    QHash<QString, QStringList> features;
    QString error;
    bool resolved = false;
    std::shared_ptr<Node> root;             // shared with each QYangNode
    QHash<QString, QStringList> identities; // the bases of each, all as "module:name"

    bool add(const QString &text, QString *name = nullptr);
    bool load(const QString &name, const QString &revision);
    bool resolve();
    // The modules and submodules that others need and that are not loaded, with one that needs each.
    QHash<QString, QString> missing() const;
    // The node of a RESTCONF path; list keys in it are ignored. The root for an empty path, null if there is none.
    const Node *nodeAt(const QString &path) const;
    QString namespaceOf(const QString &module) const;
    QString moduleOf(const QString &namespaceUri) const;
    bool isDerived(const QString &identity, const QString &base) const;
    // The type behind a leafref, and the leaf that has it; null if the path cannot be followed.
    std::shared_ptr<const Type> follow(const Node **node, const std::shared_ptr<const Type> &type) const;

private:
    bool fail(const Statement *at, const QString &message);
    bool loadDependencies();
    bool collectIdentities();
    QString qualified(const Statement *at, const QString &name) const; // "module:name" of a prefixed name
    const Statement *definition(QLatin1String keyword, const QString &name, const Statement *from) const;
    bool enabled(const Statement *statement);
    std::optional<bool> feature(const Unit *unit, const QString &expression) const;
    bool build(const Statement *statement, Node *parent, const QString &module, int depth);
    bool buildChildren(const Statement *statement, Node *parent, const QString &module, int depth);
    bool buildUses(const Statement *statement, Node *parent, const QString &module, int depth);
    std::shared_ptr<const Type> buildType(const Statement *statement, int depth);
    bool restrict(Type *type, const Statement *statement);
    bool applyProperties(const Statement *statement, Node *node, bool refine);
    Node *schemaNode(const Statement *at, Node *start, const QString &path) const;
    bool applyAugments();
    bool applyDeviations();
};

} // namespace QtYangPrivate
