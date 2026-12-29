// MIT License - see LICENSE
#include "qyangschema_p.h"

#include <QtCore/qdir.h>
#include <QtCore/qfile.h>

#include <algorithm>
#include <limits>

namespace QtYangPrivate {

namespace {

constexpr int MaximumDepth = 128; // of groupings in groupings, typedefs of typedefs and leafrefs to leafrefs

using L1 = QLatin1String;

void setUnit(Statement *statement, const Unit *unit) {
    statement->unit = unit;
    for (const auto &child : statement->children)
        setUnit(child.get(), unit);
}

QString localName(const QString &name) { return name.mid(name.indexOf(QLatin1Char(':')) + 1); }
QString prefixOf(const QString &name) {
    const qsizetype colon = name.indexOf(QLatin1Char(':'));
    return colon < 0 ? QString() : name.left(colon);
}

const struct {
    const char *name;
    Base base;
} BaseTypes[] = {{"binary", Base::Binary},
                 {"bits", Base::Bits},
                 {"boolean", Base::Boolean},
                 {"decimal64", Base::Decimal64},
                 {"empty", Base::Empty},
                 {"enumeration", Base::Enumeration},
                 {"identityref", Base::IdentityRef},
                 {"instance-identifier", Base::InstanceIdentifier},
                 {"int8", Base::Int8},
                 {"int16", Base::Int16},
                 {"int32", Base::Int32},
                 {"int64", Base::Int64},
                 {"uint8", Base::Uint8},
                 {"uint16", Base::Uint16},
                 {"uint32", Base::Uint32},
                 {"uint64", Base::Uint64},
                 {"leafref", Base::LeafRef},
                 {"string", Base::String},
                 {"union", Base::Union}};

Ranges naturalRange(Base base) {
    const auto isSigned = [](int bits) {
        const quint64 half = quint64(1) << (bits - 1);
        return Ranges{{Number{true, half}, Number{false, half - 1}}};
    };
    const auto isUnsigned = [](quint64 maximum) { return Ranges{{Number{}, Number{false, maximum}}}; };
    switch (base) {
    case Base::Int8:
        return isSigned(8);
    case Base::Int16:
        return isSigned(16);
    case Base::Int32:
        return isSigned(32);
    case Base::Int64:
    case Base::Decimal64:
        return isSigned(64);
    case Base::Uint8:
        return isUnsigned(0xff);
    case Base::Uint16:
        return isUnsigned(0xffff);
    case Base::Uint32:
        return isUnsigned(0xffffffff);
    default: // uint64, and the lengths of strings
        return isUnsigned(std::numeric_limits<quint64>::max());
    }
}

// An expression of XML Schema in the syntax of QRegularExpression: anchored, with ^ and $ as plain characters.
QString translatePattern(const QString &pattern) {
    QString result = QStringLiteral("\\A(?:");
    int brackets = 0;
    for (qsizetype i = 0; i < pattern.size(); ++i) {
        const QChar c = pattern.at(i);
        if (c == QLatin1Char('\\') && i + 1 < pattern.size()) {
            const QChar next = pattern.at(++i);
            const L1 initial("_:A-Za-z"), any("-._:A-Za-z0-9");
            if (next == QLatin1Char('i') || next == QLatin1Char('c')) {
                const L1 set = next == QLatin1Char('i') ? initial : any;
                result += brackets ? QString(set) : QLatin1Char('[') + QString(set) + QLatin1Char(']');
            } else {
                result += QString(c) + next;
            }
            continue;
        }
        if (c == QLatin1Char('['))
            ++brackets;
        else if (c == QLatin1Char(']') && brackets)
            --brackets;
        if (c == QLatin1Char('$') || (c == QLatin1Char('^') && !brackets))
            result += QLatin1Char('\\');
        result += c;
    }
    return result + QLatin1String(")\\z");
}

} // namespace

bool parseNumber(const QString &text, int fractionDigits, Number *number) {
    qsizetype i = 0;
    number->negative = text.startsWith(QLatin1Char('-'));
    if (number->negative || text.startsWith(QLatin1Char('+')))
        ++i;
    quint64 value = 0;
    int digits = 0;
    int fraction = -1; // digits after the point
    const auto append = [&value](unsigned digit) {
        if (value > (std::numeric_limits<quint64>::max() - digit) / 10)
            return false;
        value = value * 10 + digit;
        return true;
    };
    for (; i < text.size(); ++i) {
        const char16_t c = text.at(i).unicode();
        if (c == u'.' && fraction < 0 && fractionDigits > 0 && digits > 0) {
            fraction = 0;
            continue;
        }
        if (c < u'0' || c > u'9')
            return false;
        ++digits;
        if (fraction >= 0)
            ++fraction;
        if (fraction > fractionDigits)
            return false;
        if (!append(static_cast<unsigned>(c - u'0')))
            return false;
    }
    if (digits == 0 || fraction == 0)
        return false;
    for (int f = qMax(fraction, 0); f < fractionDigits; ++f) {
        if (!append(0))
            return false;
    }
    number->magnitude = value;
    if (value == 0)
        number->negative = false;
    return true;
}

const Node *Node::dataChild(const QString &wantedModule, const QString &wantedName) const {
    for (const auto &child : children) {
        if (child->kind == Kind::Choice || child->kind == Kind::Case) {
            if (const Node *found = child->dataChild(wantedModule, wantedName))
                return found;
        } else if (child->name == wantedName && (wantedModule.isEmpty() || child->module == wantedModule)) {
            return child.get();
        }
    }
    return nullptr;
}

Node *Node::schemaChild(const QString &wantedModule, const QString &wantedName) const {
    for (const auto &child : children) {
        if (child->name == wantedName && (wantedModule.isEmpty() || child->module == wantedModule))
            return child.get();
    }
    return nullptr;
}

const Node *Node::dataParent() const {
    const Node *node = parent;
    while (node && (node->kind == Kind::Choice || node->kind == Kind::Case))
        node = node->parent;
    return node;
}

void Node::appendDataChildren(QList<const Node *> *nodes) const {
    for (const auto &child : children) {
        if (child->kind == Kind::Choice || child->kind == Kind::Case)
            child->appendDataChildren(nodes);
        else
            nodes->append(child.get());
    }
}

bool Schema::fail(const Statement *at, const QString &message) {
    if (error.isEmpty())
        error = at && at->unit
                    ? QStringLiteral("%1, line %2: %3").arg(at->unit->name, QString::number(at->line), message)
                    : message;
    return false;
}

bool Schema::add(const QString &text, QString *name) {
    error.clear();
    auto unit = std::make_unique<Unit>();
    QString parseError;
    unit->root = parseStatements(text, &parseError);
    if (!unit->root)
        return fail(nullptr, parseError);
    const Statement *top = unit->root.get();
    const bool submodule = top->keyword == L1("submodule");
    unit->name = top->argument;
    if ((top->keyword != L1("module") && !submodule) || unit->name.isEmpty())
        return fail(nullptr, QStringLiteral("the text is not a YANG module"));
    unit->module = unit->name;
    unit->namespaceUri = top->value(L1("namespace"));
    unit->prefix = top->value(L1("prefix"));
    if (submodule) {
        const Statement *belongs = top->find(L1("belongs-to"));
        if (!belongs)
            return fail(nullptr, QStringLiteral("the submodule %1 belongs to no module").arg(unit->name));
        unit->module = belongs->argument;
        unit->prefix = belongs->value(L1("prefix"));
    } else if (unit->namespaceUri.isEmpty() || unit->prefix.isEmpty()) {
        return fail(nullptr, QStringLiteral("the module %1 has no namespace or prefix").arg(unit->name));
    }
    for (const auto &child : top->children) {
        if (child->keyword == L1("import"))
            unit->imports.insert(child->value(L1("prefix")), child->argument);
        else if (child->keyword == L1("include"))
            unit->includes.append(child->argument);
        else if (child->keyword == L1("revision"))
            unit->revision = qMax(unit->revision, child->argument);
    }
    setUnit(unit->root.get(), unit.get());
    if (name)
        *name = unit->name;
    // The old tree refers to the statements of a unit that is replaced.
    root.reset();
    resolved = false;
    const QString key = unit->name;
    units[key] = std::move(unit);
    return true;
}

bool Schema::load(const QString &name, const QString &revision) {
    error.clear();
    for (const QString &path : std::as_const(searchPaths)) {
        const QDir directory(path);
        // Without a revision, the newest file; plain names come before those with a revision.
        QStringList files = directory.entryList({name + L1("@*.yang")}, QDir::Files, QDir::Name);
        std::reverse(files.begin(), files.end());
        files.prepend(name + L1(".yang"));
        for (const QString &fileName : std::as_const(files)) {
            if (!revision.isEmpty() && fileName.contains(QLatin1Char('@')) &&
                fileName != name + QLatin1Char('@') + revision + L1(".yang"))
                continue;
            QFile file(directory.filePath(fileName));
            if (!file.open(QIODevice::ReadOnly))
                continue;
            QString found;
            if (!add(QString::fromUtf8(file.readAll()), &found)) {
                error = QStringLiteral("%1: %2").arg(file.fileName(), error);
                return false;
            }
            if (found != name)
                return fail(nullptr, QStringLiteral("%1 holds the module %2").arg(file.fileName(), found));
            if (revision.isEmpty() || units[name]->revision == revision)
                return true;
        }
    }
    if (!revision.isEmpty())
        return fail(nullptr, QStringLiteral("the module %1 of %2 was not found").arg(name, revision));
    return fail(nullptr, QStringLiteral("the module %1 was not found").arg(name));
}

QHash<QString, QString> Schema::missing() const {
    QHash<QString, QString> result;
    for (const auto &entry : units) {
        const Unit *unit = entry.second.get();
        QStringList needed = unit->imports.values() + unit->includes;
        if (unit->module != unit->name)
            needed.append(unit->module);
        for (const QString &name : std::as_const(needed)) {
            if (!units.count(name))
                result.insert(name, unit->name);
        }
    }
    return result;
}

bool Schema::loadDependencies() {
    for (;;) {
        const QHash<QString, QString> needed = missing();
        if (needed.isEmpty())
            return true;
        if (!load(needed.constBegin().key(), QString())) {
            error = QStringLiteral("%1 needs another module: %2").arg(needed.constBegin().value(), error);
            return false;
        }
    }
}

QString Schema::qualified(const Statement *at, const QString &name) const {
    const QString prefix = prefixOf(name);
    const Unit *unit = at->unit;
    if (prefix.isEmpty() || prefix == unit->prefix)
        return unit->module + QLatin1Char(':') + localName(name);
    return unit->imports.value(prefix) + QLatin1Char(':') + localName(name);
}

bool Schema::collectIdentities() {
    identities.clear();
    for (const auto &entry : units) {
        for (const auto &statement : entry.second->root->children) {
            if (statement->keyword != L1("identity"))
                continue;
            QStringList bases;
            for (const QString &base : statement->values(L1("base")))
                bases.append(qualified(statement.get(), base));
            identities.insert(qualified(statement.get(), statement->argument), bases);
        }
    }
    return true;
}

bool Schema::isDerived(const QString &identity, const QString &base) const {
    QStringList open = identities.value(identity);
    QStringList seen;
    while (!open.isEmpty()) {
        const QString next = open.takeLast();
        if (next == base)
            return true;
        if (seen.contains(next))
            continue;
        seen.append(next);
        open += identities.value(next);
    }
    return false;
}

QString Schema::namespaceOf(const QString &module) const {
    const auto it = units.find(module);
    if (it != units.end())
        return it->second->namespaceUri;
    // The attributes of edits belong to this module, which need not be loaded for them.
    return module == L1("ietf-netconf") ? QStringLiteral("urn:ietf:params:xml:ns:netconf:base:1.0") : QString();
}

QString Schema::moduleOf(const QString &namespaceUri) const {
    for (const auto &entry : units) {
        if (!entry.second->namespaceUri.isEmpty() && entry.second->namespaceUri == namespaceUri)
            return entry.first;
    }
    return namespaceUri == L1("urn:ietf:params:xml:ns:netconf:base:1.0") ? QStringLiteral("ietf-netconf") : QString();
}

// The typedef or grouping `name` as seen from the statement `from`.
const Statement *Schema::definition(QLatin1String keyword, const QString &name, const Statement *from) const {
    const auto search = [&](const Statement *in) -> const Statement * {
        for (const auto &child : in->children) {
            if (child->keyword == keyword && child->argument == localName(name))
                return child.get();
        }
        return nullptr;
    };
    const QString module = prefixOf(qualified(from, name));
    if (module == from->unit->module) {
        for (const Statement *scope = from->parent; scope; scope = scope->parent) {
            if (const Statement *found = search(scope))
                return found;
        }
    }
    for (const auto &entry : units) {
        if (entry.second->module == module) {
            if (const Statement *found = search(entry.second->root.get()))
                return found;
        }
    }
    return nullptr;
}

// The value of an if-feature expression (RFC 7950, 7.20.2); none if it is malformed.
std::optional<bool> Schema::feature(const Unit *unit, const QString &expression) const {
    QString spaced = expression;
    spaced.replace(L1("("), L1(" ( ")).replace(L1(")"), L1(" ) "));
    const QStringList tokens = spaced.simplified().split(QLatin1Char(' '));
    qsizetype i = 0;
    int depth = 0;
    const auto isNext = [&](const char *word) { return i < tokens.size() && tokens.at(i) == L1(word); };
    std::function<std::optional<bool>()> any;
    const std::function<std::optional<bool>()> one = [&]() -> std::optional<bool> {
        if (++depth > MaximumDepth || i >= tokens.size())
            return std::nullopt;
        if (isNext("not")) {
            ++i;
            const std::optional<bool> value = one();
            return value ? std::optional<bool>(!*value) : value;
        }
        if (isNext("(")) {
            ++i;
            const std::optional<bool> value = any();
            if (!isNext(")"))
                return std::nullopt;
            ++i;
            return value;
        }
        const QString &name = tokens.at(i++);
        const QString prefix = prefixOf(name);
        const QString module = prefix.isEmpty() || prefix == unit->prefix ? unit->module : unit->imports.value(prefix);
        const auto listed = features.constFind(module);
        return listed == features.constEnd() || listed->contains(localName(name));
    };
    const auto all = [&]() -> std::optional<bool> {
        std::optional<bool> value = one();
        while (value && isNext("and")) {
            ++i;
            const std::optional<bool> next = one();
            value = next ? std::optional<bool>(*value && *next) : next;
        }
        return value;
    };
    any = [&]() -> std::optional<bool> {
        std::optional<bool> value = all();
        while (value && isNext("or")) {
            ++i;
            const std::optional<bool> next = all();
            value = next ? std::optional<bool>(*value || *next) : next;
        }
        return value;
    };
    const std::optional<bool> value = any();
    return i == tokens.size() ? value : std::nullopt;
}

bool Schema::enabled(const Statement *statement) {
    for (const auto &child : statement->children) {
        if (child->keyword != L1("if-feature"))
            continue;
        const std::optional<bool> value = feature(child->unit, child->argument);
        if (!value)
            fail(child.get(), QStringLiteral("\"%1\" is not a feature expression").arg(child->argument));
        if (!value.value_or(false))
            return false;
    }
    return true;
}

bool Schema::restrict(Type *type, const Statement *statement) {
    const bool number = type->base >= Base::Int8 && type->base <= Base::Uint64;
    for (const auto &child : statement->children) {
        const QString &keyword = child->keyword;
        if (keyword == L1("fraction-digits")) {
            type->fractionDigits = child->argument.toInt();
            if (type->fractionDigits < 1 || type->fractionDigits > 18)
                return fail(child.get(), QStringLiteral("fraction-digits is out of range"));
        } else if (keyword == L1("pattern")) {
            Pattern pattern;
            pattern.text = child->argument;
            pattern.expression.setPattern(translatePattern(child->argument));
            pattern.invert = child->value(L1("modifier")) == L1("invert-match");
            // Blocks of Unicode and class subtraction have no counterpart; the server checks those.
            if (pattern.expression.isValid())
                type->patterns.append(pattern);
        } else if (keyword == L1("path")) {
            type->path = child->argument;
            type->unit = child->unit;
        } else if (keyword == L1("base")) {
            type->identities.append(qualified(child.get(), child->argument));
            if (!identities.contains(type->identities.last()))
                return fail(child.get(), QStringLiteral("unknown identity %1").arg(child->argument));
        }
    }
    QStringList names;
    for (const auto &child : statement->children) {
        if ((child->keyword == L1("enum") || child->keyword == L1("bit")) && enabled(child.get()))
            names.append(child->argument);
    }
    if (!names.isEmpty())
        type->names = names;
    // After fraction-digits, which the numbers of a range depend on.
    const Statement *range = statement->find(L1("range"));
    if (!range)
        range = statement->find(L1("length"));
    if (!range)
        return error.isEmpty();
    const Ranges outer = type->ranges.isEmpty()
                             ? naturalRange(number || type->base == Base::Decimal64 ? type->base : Base::Uint64)
                             : type->ranges.last();
    Ranges ranges;
    for (const QString &part : range->argument.split(QLatin1Char('|'))) {
        const QStringList ends = part.split(L1(".."));
        Number bounds[2];
        for (int i = 0; i < 2; ++i) {
            const QString text = ends.value(ends.size() > 1 ? i : 0).trimmed();
            if (text == L1("min"))
                bounds[i] = outer.first().first;
            else if (text == L1("max"))
                bounds[i] = outer.last().second;
            else if (ends.size() > 2 || !parseNumber(text, type->fractionDigits, &bounds[i]))
                return fail(range, QStringLiteral("\"%1\" is not a range").arg(range->argument));
        }
        ranges.append({bounds[0], bounds[1]});
    }
    type->ranges.append(ranges);
    return error.isEmpty();
}

std::shared_ptr<const Type> Schema::buildType(const Statement *statement, int depth) {
    if (depth > MaximumDepth) {
        fail(statement, QStringLiteral("the type %1 is defined by itself").arg(statement->argument));
        return nullptr;
    }
    auto type = std::make_shared<Type>();
    bool builtIn = false;
    for (const auto &entry : BaseTypes) {
        if (statement->argument == L1(entry.name)) {
            type->base = entry.base;
            builtIn = true;
        }
    }
    if (builtIn) {
        if (type->base >= Base::Int8 && type->base <= Base::Uint64)
            type->ranges.append(naturalRange(type->base));
    } else {
        const Statement *definition = this->definition(L1("typedef"), statement->argument, statement);
        const Statement *base = definition ? definition->find(L1("type")) : nullptr;
        if (!base) {
            fail(statement, QStringLiteral("unknown type %1").arg(statement->argument));
            return nullptr;
        }
        const std::shared_ptr<const Type> derived = buildType(base, depth + 1);
        if (!derived)
            return nullptr;
        *type = *derived;
        if (const Statement *value = definition->find(L1("default")))
            type->defaultValue = value->argument.isNull() ? QStringLiteral("") : value->argument;
        if (const Statement *unit = definition->find(L1("units")))
            type->units = unit->argument;
    }
    if (type->base == Base::Union && builtIn) {
        for (const auto &child : statement->children) {
            if (child->keyword != L1("type"))
                continue;
            const std::shared_ptr<const Type> member = buildType(child.get(), depth + 1);
            if (!member)
                return nullptr;
            type->members.push_back(member);
        }
    }
    return restrict(type.get(), statement) ? type : nullptr;
}

// Takes over the substatements that a refine and a deviation can change too.
bool Schema::applyProperties(const Statement *statement, Node *node, bool refine) {
    bool replaced = false; // the defaults: a leaf-list has several, and a refinement replaces them all
    for (const auto &child : statement->children) {
        const QString &keyword = child->keyword;
        const QString &argument = child->argument;
        if (keyword == L1("config")) {
            node->ownConfig = argument == L1("true");
        } else if (keyword == L1("mandatory")) {
            node->mandatory = argument == L1("true");
        } else if (keyword == L1("presence")) {
            node->presence = true;
        } else if (keyword == L1("min-elements")) {
            node->minimum = argument.toULongLong();
        } else if (keyword == L1("max-elements")) {
            node->maximum = argument.toULongLong(); // 0 for "unbounded"
        } else if (keyword == L1("when")) {
            node->conditional = true;
        } else if (keyword == L1("description")) {
            node->description = argument;
        } else if (keyword == L1("units")) {
            node->units = argument;
        } else if (keyword == L1("default") && (node->kind == Kind::Leaf || node->kind == Kind::LeafList)) {
            if (!replaced)
                node->defaults.clear();
            replaced = true;
            node->defaults.append(argument);
        } else if (keyword == L1("unique") && !refine) {
            node->uniques.append(argument.simplified().split(QLatin1Char(' ')));
        } else if (keyword == L1("key") && !refine) {
            node->keys = argument.simplified().split(QLatin1Char(' '));
        } else if (keyword == L1("type")) {
            node->type = buildType(child.get(), 0);
            if (!node->type)
                return false;
        }
    }
    return true;
}

bool Schema::buildChildren(const Statement *statement, Node *parent, const QString &module, int depth) {
    for (const auto &child : statement->children) {
        if (!build(child.get(), parent, module, depth))
            return false;
    }
    return error.isEmpty();
}

bool Schema::build(const Statement *statement, Node *parent, const QString &module, int depth) {
    static const struct {
        const char *keyword;
        Kind kind;
    } kinds[] = {{"container", Kind::Container},
                 {"list", Kind::List},
                 {"leaf", Kind::Leaf},
                 {"leaf-list", Kind::LeafList},
                 {"choice", Kind::Choice},
                 {"case", Kind::Case},
                 {"anydata", Kind::AnyData},
                 {"anyxml", Kind::AnyXml},
                 {"rpc", Kind::Rpc},
                 {"action", Kind::Rpc},
                 {"input", Kind::Input},
                 {"output", Kind::Output},
                 {"notification", Kind::Notification}};
    if (depth > MaximumDepth)
        return fail(statement, QStringLiteral("the nodes are nested too deeply"));
    if (statement->keyword == L1("uses"))
        return !enabled(statement) ? error.isEmpty() : buildUses(statement, parent, module, depth);
    auto node = std::make_unique<Node>();
    bool found = false;
    for (const auto &entry : kinds) {
        if (statement->keyword == L1(entry.keyword)) {
            node->kind = entry.kind;
            found = true;
        }
    }
    if (!found)
        return true;
    if (!enabled(statement))
        return error.isEmpty();
    if (parent->kind == Kind::Choice && node->kind != Kind::Case) { // a case of one node, written without "case"
        auto shorthand = std::make_unique<Node>();
        shorthand->kind = Kind::Case;
        shorthand->name = statement->argument;
        shorthand->module = module;
        shorthand->parent = parent;
        parent->children.push_back(std::move(shorthand));
        parent = parent->children.back().get();
    }
    node->name = node->kind == Kind::Input    ? QStringLiteral("input")
                 : node->kind == Kind::Output ? QStringLiteral("output")
                                              : statement->argument;
    node->module = module;
    node->parent = parent;
    Node *raw = node.get();
    if (!applyProperties(statement, raw, false))
        return false;
    if ((raw->kind == Kind::Leaf || raw->kind == Kind::LeafList) && !raw->type)
        return fail(statement, QStringLiteral("%1 has no type").arg(raw->name));
    parent->children.push_back(std::move(node));
    if (!buildChildren(statement, raw, module, depth + 1))
        return false;
    if (raw->kind == Kind::Rpc) { // both exist even if they are not written, so that they can be augmented
        for (const Kind kind : {Kind::Input, Kind::Output}) {
            const QString name = kind == Kind::Input ? QStringLiteral("input") : QStringLiteral("output");
            if (raw->schemaChild(module, name))
                continue;
            auto missing = std::make_unique<Node>();
            missing->kind = kind;
            missing->name = name;
            missing->module = module;
            missing->parent = raw;
            raw->children.push_back(std::move(missing));
        }
    }
    return true;
}

bool Schema::buildUses(const Statement *statement, Node *parent, const QString &module, int depth) {
    const Statement *grouping = definition(L1("grouping"), statement->argument, statement);
    if (!grouping)
        return fail(statement, QStringLiteral("unknown grouping %1").arg(statement->argument));
    const std::size_t before = parent->children.size();
    if (!buildChildren(grouping, parent, module, depth + 1))
        return false;
    if (statement->find(L1("when"))) {
        for (std::size_t i = before; i < parent->children.size(); ++i)
            parent->children[i]->conditional = true;
    }
    for (const auto &child : statement->children) {
        const bool refine = child->keyword == L1("refine");
        if ((!refine && child->keyword != L1("augment")) || !enabled(child.get()))
            continue;
        Node *target = schemaNode(child.get(), parent, child->argument);
        if (!target)
            return fail(child.get(), QStringLiteral("there is no node %1").arg(child->argument));
        if (refine) {
            if (!applyProperties(child.get(), target, true))
                return false;
        } else if (!buildChildren(child.get(), target, module, depth + 1)) {
            return false;
        }
    }
    return error.isEmpty();
}

// The node of a schema node identifier: absolute from the root, or from `start`.
Node *Schema::schemaNode(const Statement *at, Node *start, const QString &path) const {
    const bool absolute = path.startsWith(QLatin1Char('/'));
    Node *node = absolute ? root.get() : start;
    for (const QString &step : path.split(QLatin1Char('/'), Qt::SkipEmptyParts)) {
        // The nodes of a grouping belong to the module that uses it, whatever the prefix.
        const QString wanted = absolute ? prefixOf(qualified(at, step.trimmed())) : QString();
        node = node->schemaChild(wanted, localName(step.trimmed()));
        if (!node)
            return nullptr;
    }
    return node;
}

bool Schema::applyAugments() {
    QList<const Statement *> open;
    for (const auto &entry : units) {
        for (const auto &statement : entry.second->root->children) {
            if (statement->keyword == L1("augment") && enabled(statement.get()))
                open.append(statement.get());
        }
    }
    // An augment may add to what another one adds.
    while (!open.isEmpty() && error.isEmpty()) {
        QList<const Statement *> later;
        for (const Statement *statement : std::as_const(open)) {
            Node *target = schemaNode(statement, nullptr, statement->argument);
            if (!target) {
                later.append(statement);
                continue;
            }
            const std::size_t before = target->children.size();
            if (!buildChildren(statement, target, statement->unit->module, 0))
                return false;
            if (statement->find(L1("when"))) {
                for (std::size_t i = before; i < target->children.size(); ++i)
                    target->children[i]->conditional = true;
            }
        }
        if (later.size() == open.size()) {
            // With features turned off, the target may be gone as well.
            if (!features.isEmpty())
                return true;
            return fail(later.first(), QStringLiteral("there is no node %1").arg(later.first()->argument));
        }
        open = later;
    }
    return error.isEmpty();
}

bool Schema::applyDeviations() {
    for (const auto &entry : units) {
        for (const auto &statement : entry.second->root->children) {
            if (statement->keyword != L1("deviation"))
                continue;
            Node *target = schemaNode(statement.get(), nullptr, statement->argument);
            if (!target)
                continue; // turned off by a feature, or removed by another deviation
            for (const auto &change : statement->children) {
                if (change->keyword != L1("deviate"))
                    continue;
                if (change->argument == L1("not-supported")) {
                    auto &siblings = target->parent->children;
                    siblings.erase(std::find_if(siblings.begin(), siblings.end(),
                                                [target](const auto &node) { return node.get() == target; }));
                    break;
                }
                if (change->argument == L1("delete")) {
                    if (change->find(L1("unique")))
                        target->uniques.clear();
                    if (change->find(L1("units")))
                        target->units.clear();
                    for (const QString &value : change->values(L1("default")))
                        target->defaults.removeAll(value);
                } else if (!applyProperties(change.get(), target, false)) {
                    return false;
                }
            }
        }
    }
    return error.isEmpty();
}

bool Schema::resolve() {
    if (resolved)
        return true;
    error.clear();
    if (!loadDependencies())
        return false;
    root = std::make_shared<Node>();
    bool ok = collectIdentities();
    for (auto it = units.begin(); ok && it != units.end(); ++it)
        ok = buildChildren(it->second->root.get(), root.get(), it->second->module, 0);
    if (!ok || !applyAugments() || !applyDeviations()) {
        root.reset();
        return false;
    }
    const std::function<void(Node *, bool)> inherit = [&inherit](Node *node, bool config) {
        node->config = node->ownConfig.value_or(config);
        for (const auto &child : node->children)
            inherit(child.get(), node->config);
    };
    inherit(root.get(), true);
    resolved = true;
    return true;
}

const Node *Schema::nodeAt(const QString &path) const {
    const Node *node = root.get();
    for (const QString &part : path.split(QLatin1Char('/'), Qt::SkipEmptyParts)) {
        const QString name = part.left(part.indexOf(QLatin1Char('=')));
        const QString step = part.contains(QLatin1Char('=')) ? name : part;
        const QString module = prefixOf(step);
        if (!node || (module.isEmpty() && node->kind == Kind::Root))
            return nullptr;
        node = node->dataChild(module.isEmpty() ? node->module : module, localName(step));
    }
    return node;
}

std::shared_ptr<const Type> Schema::follow(const Node **node, const std::shared_ptr<const Type> &first) const {
    std::shared_ptr<const Type> type = first;
    static const QRegularExpression predicates(QStringLiteral("\\[[^\\]]*\\]"));
    for (int hops = 0; type && type->base == Base::LeafRef; ++hops) {
        if (hops > MaximumDepth)
            return nullptr;
        QString path = type->path;
        path.remove(predicates);
        path.remove(L1("current()/"));
        const Node *target = *node;
        if (path.startsWith(QLatin1Char('/')))
            target = root.get();
        for (const QString &part : path.split(QLatin1Char('/'), Qt::SkipEmptyParts)) {
            const QString step = part.trimmed();
            if (!target)
                return nullptr;
            if (step == L1("..")) {
                target = target->dataParent();
                continue;
            }
            const QString prefix = prefixOf(step);
            const QString module = prefix.isEmpty()               ? QString()
                                   : prefix == type->unit->prefix ? type->unit->module
                                                                  : type->unit->imports.value(prefix);
            // In a grouping the prefix of its own module stands for the module that uses it.
            const Node *next = target->dataChild(module, localName(step));
            target = next ? next : target->dataChild(QString(), localName(step));
        }
        if (!target || !target->type)
            return nullptr;
        *node = target;
        type = target->type;
    }
    return type;
}

} // namespace QtYangPrivate
