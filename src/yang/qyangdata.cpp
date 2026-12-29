// MIT License - see LICENSE
#include "qyangdata_p.h"

#include <QtCore/qjsonarray.h>
#include <QtCore/qset.h>
#include <QtCore/qxmlstream.h>

#include <cmath>

namespace QtYangPrivate {

namespace {

using L1 = QLatin1String;

const L1 RestconfNamespace("urn:ietf:params:xml:ns:yang:ietf-restconf");
const L1 NetconfNamespace("urn:ietf:params:xml:ns:netconf:base:1.0");

bool isNumber(Base base) { return base >= Base::Int8 && base <= Base::Uint64; }
// The numbers that JSON writes as strings (RFC 7951, 6.1).
bool isLong(Base base) { return base == Base::Int64 || base == Base::Uint64 || base == Base::Decimal64; }

bool inRanges(const Type &type, const Number &number) {
    for (const Ranges &ranges : type.ranges) {
        bool inside = false;
        for (const auto &range : ranges)
            inside = inside || (!(number < range.first) && !(range.second < number));
        if (!inside)
            return false;
    }
    return true;
}

bool lengthFits(const Type &type, qsizetype length) {
    return inRanges(type, Number{false, static_cast<quint64>(length)});
}

qsizetype characters(const QString &text) {
    qsizetype count = 0;
    for (const QChar c : text)
        count += c.isLowSurrogate() ? 0 : 1;
    return count;
}

// Checks a value in the form that both encodings share. Names of identities and instance identifiers have the form
// of JSON. Returns the reason if it does not fit, else an empty string.
QString checkText(const Schema &schema, const Type &type, const QString &text) {
    if (isNumber(type.base) || type.base == Base::Decimal64) {
        Number number;
        if (!parseNumber(text, type.fractionDigits, &number))
            return QStringLiteral("\"%1\" is not a number of this type").arg(text);
        return inRanges(type, number) ? QString() : QStringLiteral("%1 is out of range").arg(text);
    }
    switch (type.base) {
    case Base::Boolean:
        return text == L1("true") || text == L1("false") ? QString()
                                                         : QStringLiteral("\"%1\" is not a boolean").arg(text);
    case Base::Empty:
        return text.isEmpty() ? QString() : QStringLiteral("the value must be empty");
    case Base::Enumeration:
        return type.names.contains(text) ? QString() : QStringLiteral("\"%1\" is not one of the values").arg(text);
    case Base::Bits: {
        QStringList bits = text.simplified().split(QLatin1Char(' '), Qt::SkipEmptyParts);
        for (const QString &bit : std::as_const(bits)) {
            if (!type.names.contains(bit))
                return QStringLiteral("\"%1\" is not one of the bits").arg(bit);
        }
        return bits.removeDuplicates() == 0 ? QString() : QStringLiteral("a bit is there twice");
    }
    case Base::Binary: {
        QByteArray encoded = text.toLatin1();
        encoded.replace("\n", "").replace("\r", "").replace(" ", "");
        const auto decoded = QByteArray::fromBase64Encoding(encoded, QByteArray::AbortOnBase64DecodingErrors);
        if (!decoded)
            return QStringLiteral("the value is not Base64");
        return lengthFits(type, decoded.decoded.size()) ? QString()
                                                        : QStringLiteral("the length of the value is out of range");
    }
    case Base::String:
        if (!lengthFits(type, characters(text)))
            return QStringLiteral("the length of \"%1\" is out of range").arg(text);
        for (const Pattern &pattern : type.patterns) {
            if (pattern.expression.match(text).hasMatch() == pattern.invert)
                return QStringLiteral("\"%1\" does not match the pattern %2").arg(text, pattern.text);
        }
        return QString();
    case Base::IdentityRef:
        for (const QString &base : type.identities) {
            if (!schema.isDerived(text, base))
                return QStringLiteral("\"%1\" is not an identity derived from %2").arg(text, base);
        }
        return QString();
    case Base::InstanceIdentifier:
        return text.startsWith(QLatin1Char('/')) ? QString()
                                                 : QStringLiteral("\"%1\" is not an instance identifier").arg(text);
    default:
        return QString();
    }
}

// Calls `name` for each node name of an instance identifier with its prefix, which may be empty, and with whether it
// is a step of the path rather than in a predicate; it returns what to write in its place.
template <typename Function> QString mapNames(const QString &path, Function name) {
    QString result;
    QChar quote;
    int brackets = 0;
    for (qsizetype i = 0; i < path.size();) {
        const QChar c = path.at(i);
        if (!quote.isNull()) {
            if (c == quote)
                quote = QChar();
        } else if (c == QLatin1Char('"') || c == QLatin1Char('\'')) {
            quote = c;
        } else if (c == QLatin1Char('[')) {
            ++brackets;
        } else if (c == QLatin1Char(']')) {
            --brackets;
        } else if (c.isLetter() || c == QLatin1Char('_')) {
            const qsizetype start = i;
            while (i < path.size() && (path.at(i).isLetterOrNumber() || QStringLiteral("_-.:").contains(path.at(i))))
                ++i;
            const QString word = path.mid(start, i - start);
            const qsizetype colon = word.indexOf(QLatin1Char(':'));
            result += name(colon < 0 ? QString() : word.left(colon), word.mid(colon + 1), brackets == 0);
            continue;
        }
        result += c;
        ++i;
    }
    return result;
}

// A value as XML text, with the prefixes that it needs.
struct XmlValue {
    QString text;
    QMap<QString, QString> prefixes;
};

QString toXmlValue(const Schema &schema, const Node *node, const std::shared_ptr<const Type> &declared,
                   const QJsonValue &value, XmlValue *out, int depth = 0) {
    const Node *owner = node;
    const std::shared_ptr<const Type> type = schema.follow(&owner, declared);
    if (!type || depth > 16) { // a leafref that cannot be followed: any scalar will do
        out->text = value.isBool()     ? QString::fromLatin1(value.toBool() ? "true" : "false")
                    : value.isDouble() ? QString::number(value.toDouble(), 'g', 17)
                                       : value.toString();
        return QString();
    }
    if (type->base == Base::Union) {
        for (const auto &member : type->members) {
            XmlValue candidate;
            if (toXmlValue(schema, owner, member, value, &candidate, depth + 1).isEmpty()) {
                *out = candidate;
                return QString();
            }
        }
        return QStringLiteral("the value fits no member of the union");
    }
    if (type->base == Base::Empty) {
        const QJsonArray array = value.toArray();
        return value.isArray() && array.size() == 1 && array.at(0).isNull()
                   ? QString()
                   : QStringLiteral("an empty leaf is written as [null]");
    }
    if (type->base == Base::Boolean) {
        if (!value.isBool())
            return QStringLiteral("a boolean is expected");
        out->text = QString::fromLatin1(value.toBool() ? "true" : "false");
        return QString();
    }
    if (isNumber(type->base) && !isLong(type->base)) {
        const double number = value.toDouble();
        if (!value.isDouble() || number != std::floor(number) || std::fabs(number) > 1e10)
            return QStringLiteral("an integer is expected");
        out->text = QString::number(static_cast<qint64>(number));
    } else {
        if (!value.isString())
            return isLong(type->base) ? QStringLiteral("a number of 64 bits is written as a string")
                                      : QStringLiteral("a string is expected");
        out->text = value.toString();
    }
    if (type->base == Base::IdentityRef && !out->text.contains(QLatin1Char(':')))
        out->text.prepend(node->module + QLatin1Char(':'));
    QString reason = checkText(schema, *type, out->text);
    if (!reason.isEmpty())
        return reason;
    if (type->base == Base::IdentityRef) {
        const QString module = out->text.left(out->text.indexOf(QLatin1Char(':')));
        out->prefixes.insert(module, schema.namespaceOf(module));
    } else if (type->base == Base::InstanceIdentifier) {
        QString module, unknown;
        out->text = mapNames(out->text, [&](const QString &prefix, const QString &name, bool step) {
            const QString of = prefix.isEmpty() ? module : prefix;
            if (step)
                module = of;
            if (schema.namespaceOf(of).isEmpty())
                unknown = of;
            out->prefixes.insert(of, schema.namespaceOf(of));
            return of + QLatin1Char(':') + name;
        });
        if (!unknown.isNull())
            return QStringLiteral("the instance identifier names the unknown module \"%1\"").arg(unknown);
    }
    return QString();
}

QString toJsonValue(const Schema &schema, const Node *node, const std::shared_ptr<const Type> &declared,
                    const Element &element, QJsonValue *out, int depth = 0) {
    const Node *owner = node;
    const std::shared_ptr<const Type> type = schema.follow(&owner, declared);
    if (!type || depth > 16) {
        *out = element.text;
        return QString();
    }
    if (type->base == Base::Union) {
        for (const auto &member : type->members) {
            if (toJsonValue(schema, owner, member, element, out, depth + 1).isEmpty())
                return QString();
        }
        return QStringLiteral("\"%1\" fits no member of the union").arg(element.text);
    }
    QString text = type->base == Base::String ? element.text : element.text.trimmed();
    QString unknown;
    const auto moduleFor = [&](const QString &prefix) {
        const QString uri = element.prefixes.value(prefix);
        const QString module = schema.moduleOf(uri);
        if (module.isEmpty() && unknown.isEmpty())
            unknown = uri.isEmpty()
                          ? QStringLiteral("\"%1\" has a prefix that is not declared").arg(element.text)
                          : QStringLiteral("\"%1\" is of %2, whose module is not loaded").arg(element.text, uri);
        return module;
    };
    if (type->base == Base::IdentityRef) {
        const qsizetype colon = text.indexOf(QLatin1Char(':'));
        text = moduleFor(colon < 0 ? QString() : text.left(colon)) + QLatin1Char(':') + text.mid(colon + 1);
    } else if (type->base == Base::InstanceIdentifier) {
        QString module;
        text = mapNames(text, [&](const QString &prefix, const QString &name, bool step) {
            const QString of = moduleFor(prefix);
            const bool same = of == module;
            if (step)
                module = of;
            return same ? name : of + QLatin1Char(':') + name;
        });
    }
    if (!unknown.isEmpty())
        return unknown;
    QString reason = checkText(schema, *type, text);
    if (!reason.isEmpty())
        return reason;
    if (type->base == Base::Empty)
        *out = QJsonArray{QJsonValue()};
    else if (type->base == Base::Boolean)
        *out = text == L1("true");
    else if (isNumber(type->base) && !isLong(type->base))
        *out = QJsonValue(static_cast<qint64>(text.toLongLong()));
    else
        *out = text;
    return QString();
}

QString childPath(const QString &path, const QString &name) { return path + QLatin1Char('/') + name; }

QString keySuffix(const QStringList &keys, const QJsonObject &entry) {
    QStringList values;
    for (const QString &key : keys)
        values.append(entry.value(key).toVariant().toString());
    return keys.isEmpty() ? QString() : QLatin1Char('=') + values.join(QLatin1Char(','));
}

} // namespace

// ---- JSON

void JsonWalker::open(const Node *node, const QString &outer, const QString &attributes) {
    if (!m_xml)
        return;
    *m_xml += QLatin1Char('<') + node->name;
    if (node->module != outer)
        *m_xml += L1(" xmlns=\"") + m_schema.namespaceOf(node->module).toHtmlEscaped() + QLatin1Char('"');
    *m_xml += attributes + QLatin1Char('>');
}

void JsonWalker::close(const Node *node) {
    if (m_xml)
        *m_xml += L1("</") + node->name + QLatin1Char('>');
}

// The XML attributes for the annotations (RFC 7952) of one node.
QString JsonWalker::attributes(const QJsonValue &annotation, const QString &path) {
    QString result;
    const QJsonObject object = annotation.toObject();
    int number = 0;
    for (auto it = object.constBegin(); it != object.constEnd(); ++it) {
        const qsizetype colon = it.key().indexOf(QLatin1Char(':'));
        const QString uri = m_schema.namespaceOf(it.key().left(qMax(colon, qsizetype(0))));
        if (uri.isEmpty()) {
            fail(path, QStringLiteral("the annotation %1 is of no known module").arg(it.key()));
            continue;
        }
        const QString prefix = QStringLiteral("a%1").arg(++number);
        result += QStringLiteral(" xmlns:%1=\"%2\" %1:%3=\"%4\"")
                      .arg(prefix, uri.toHtmlEscaped(), it.key().mid(colon + 1),
                           it.value().toVariant().toString().toHtmlEscaped());
    }
    return result;
}

void JsonWalker::walk(const Node *parent, const QJsonObject &object, const QString &path) {
    const QLatin1String restconfData("ietf-restconf:data");
    if (parent->kind == Kind::Root && object.size() == 1 && object.contains(restconfData)) {
        if (m_xml)
            *m_xml += L1("<data xmlns=\"") + RestconfNamespace + L1("\">");
        walkMembers(parent, object.value(restconfData).toObject(), path, QString(), true);
        if (m_xml)
            *m_xml += L1("</data>");
        return;
    }
    walkMembers(parent, object, path, QString(), true);
}

void JsonWalker::walkMembers(const Node *parent, const QJsonObject &object, const QString &path, const QString &outer,
                             bool whole) {
    QList<Member> members;
    QHash<const Node *, QJsonValue> annotations;
    for (auto it = object.constBegin(); it != object.constEnd(); ++it) {
        QString name = it.key();
        if (name == L1("@"))
            continue; // belongs to the parent, which has written it
        const bool annotation = name.startsWith(QLatin1Char('@'));
        if (annotation)
            name.remove(0, 1);
        const qsizetype colon = name.indexOf(QLatin1Char(':'));
        if (colon < 0 && parent->kind == Kind::Root) {
            fail(childPath(path, name), QStringLiteral("the name of the module is missing"));
            continue;
        }
        const Node *node = parent->dataChild(colon < 0 ? parent->module : name.left(colon), name.mid(colon + 1));
        if (!node || node->kind == Kind::Rpc) {
            fail(childPath(path, name), QStringLiteral("there is no such node in the schema"));
            continue;
        }
        if (annotation) {
            annotations.insert(node, it.value());
            continue;
        }
        for (const Member &other : std::as_const(members)) {
            if (other.node == node)
                fail(childPath(path, name), QStringLiteral("the node is there twice"));
        }
        members.append({node, name, it.value()});
    }
    // XML has the keys of a list first (RFC 7950, 7.8.5) and parameters in the order of the schema (7.14.4).
    QList<Member> ordered;
    for (const QString &key : parent->keys) {
        for (const Member &member : std::as_const(members)) {
            if (member.node->name == key && member.node->module == parent->module)
                ordered.append(member);
        }
    }
    const qsizetype keys = ordered.size();
    QList<const Node *> nodes;
    if (members.size() > keys)
        parent->appendDataChildren(&nodes);
    for (const Node *node : std::as_const(nodes)) {
        for (const Member &member : std::as_const(members)) {
            const bool isKey =
                parent->kind == Kind::List && node->module == parent->module && parent->keys.contains(node->name);
            if (member.node == node && !isKey)
                ordered.append(member);
        }
    }
    for (const Member &member : std::as_const(ordered))
        walkMember(member, annotations.value(member.node), childPath(path, member.key), outer);
    // What else the node has that the data as a whole is in is not known.
    if (!whole)
        checkRequired(parent, members, path);
}

void JsonWalker::walkMember(const Member &member, const QJsonValue &annotation, const QString &path,
                            const QString &outer) {
    const Node *node = member.node;
    if (m_options.testFlag(QYangContext::ConfigOnly) && !node->config)
        fail(path, QStringLiteral("the node is state, not configuration"));
    switch (node->kind) {
    case Kind::List:
        if (!member.value.isArray())
            fail(path, QStringLiteral("a list is written as an array"));
        else
            walkEntries(node, member.value.toArray(), path, outer);
        return;
    case Kind::LeafList: {
        if (!member.value.isArray()) {
            fail(path, QStringLiteral("a leaf-list is written as an array"));
            return;
        }
        const QJsonArray values = member.value.toArray();
        const QJsonArray each = annotation.toArray();
        for (qsizetype i = 0; i < values.size(); ++i) {
            walkScalar(node, values.at(i), each.at(i), path, outer);
            // Configuration has no value twice; state may (RFC 7950, 7.7).
            for (qsizetype j = 0; node->config && j < i; ++j) {
                if (values.at(j) == values.at(i))
                    fail(path, QStringLiteral("a value is there twice"));
            }
        }
        return;
    }
    case Kind::Leaf:
        walkScalar(node, member.value, annotation, path, outer);
        return;
    case Kind::AnyXml:
        open(node, outer, attributes(annotation, path));
        if (m_xml && (member.value.isArray() || member.value.isObject()))
            fail(path, QStringLiteral("an array or object in anyxml has no form in XML"));
        else if (m_xml) // null becomes an empty element
            *m_xml += member.value.toVariant().toString().toHtmlEscaped();
        close(node);
        return;
    default:
        break;
    }
    if (!member.value.isObject()) {
        fail(path, QStringLiteral("an object is expected"));
        return;
    }
    const QJsonObject object = member.value.toObject();
    open(node, outer, attributes(object.value(L1("@")), path));
    if (node->kind != Kind::AnyData)
        walkMembers(node, object, path, node->module);
    else if (m_xml && !object.isEmpty()) // data of any module, as at the top
        walkMembers(m_schema.root.get(), object, path, QString(), true);
    close(node);
}

void JsonWalker::walkEntries(const Node *list, const QJsonArray &entries, const QString &path, const QString &outer) {
    QSet<QString> seen;
    for (const QJsonValue value : entries) {
        const QJsonObject entry = value.toObject();
        const QString entryPath = path + keySuffix(list->keys, entry);
        if (!value.isObject()) {
            fail(path, QStringLiteral("an entry of a list is an object"));
            continue;
        }
        bool complete = true;
        for (const QString &key : list->keys) {
            if (!entry.contains(key) && !entry.contains(list->module + QLatin1Char(':') + key)) {
                fail(entryPath, QStringLiteral("the key %1 is missing").arg(key));
                complete = false;
            }
        }
        if (!list->keys.isEmpty() && complete) {
            QString key;
            for (const QString &name : list->keys)
                key += entry.value(name).toVariant().toString() + QChar(0);
            if (seen.contains(key))
                fail(entryPath, QStringLiteral("two entries have the same key"));
            seen.insert(key);
        }
        open(list, outer, attributes(entry.value(L1("@")), entryPath));
        walkMembers(list, entry, entryPath, list->module);
        close(list);
    }
    for (const QStringList &unique : list->uniques) {
        QSet<QString> values;
        for (const QJsonValue value : entries) {
            QString combined;
            bool complete = true;
            for (const QString &path_ : unique) {
                QJsonValue at = value;
                for (const QString &step : path_.split(QLatin1Char('/')))
                    at = at.toObject().value(step.mid(step.indexOf(QLatin1Char(':')) + 1));
                complete = complete && !at.isUndefined();
                combined += at.toVariant().toString() + QChar(0);
            }
            if (complete && values.contains(combined))
                fail(path, QStringLiteral("two entries have the same %1").arg(unique.join(L1(" and "))));
            if (complete)
                values.insert(combined);
        }
    }
}

void JsonWalker::walkScalar(const Node *node, const QJsonValue &value, const QJsonValue &annotation,
                            const QString &path, const QString &outer) {
    XmlValue xml;
    // An edit that deletes a leaf need not give its value.
    if (!value.isNull() || !annotation.isObject()) {
        const QString reason = toXmlValue(m_schema, node, node->type, value, &xml);
        if (!reason.isEmpty())
            fail(path, reason);
    }
    QString extra = attributes(annotation, path);
    for (auto it = xml.prefixes.constBegin(); it != xml.prefixes.constEnd(); ++it)
        extra += L1(" xmlns:") + it.key() + L1("=\"") + it.value().toHtmlEscaped() + QLatin1Char('"');
    open(node, outer, extra);
    if (m_xml)
        *m_xml += xml.text.toHtmlEscaped();
    close(node);
}

void JsonWalker::checkRequired(const Node *parent, const QList<Member> &members, const QString &path) {
    // Whether a member is `node`, or in it if it is a choice or a case.
    const auto has = [&members](const Node *node) {
        for (const Member &member : members) {
            const Node *n = member.node;
            while (n != node && n->parent && (n->parent->kind == Kind::Case || n->parent->kind == Kind::Choice))
                n = n->parent;
            if (n == node)
                return true;
        }
        return false;
    };
    for (const auto &child : parent->children) {
        const Node *node = child.get();
        const QString nodePath = childPath(path, node->name);
        if (node->kind == Kind::Choice) {
            const Node *chosen = nullptr;
            for (const auto &option : node->children) {
                if (!has(option.get()))
                    continue;
                if (chosen)
                    fail(nodePath, QStringLiteral("nodes of the cases %1 and %2 exclude each other")
                                       .arg(chosen->name, option->name));
                chosen = option.get();
            }
            if (chosen)
                checkRequired(chosen, members, path);
            else if (node->mandatory && !node->conditional && !partial())
                fail(nodePath, QStringLiteral("one of the cases is mandatory"));
            continue;
        }
        if (partial() || node->conditional || node->kind == Kind::Rpc || node->kind == Kind::Notification ||
            (!node->config && m_options.testFlag(QYangContext::ConfigOnly)))
            continue;
        const bool present = has(node);
        if (node->mandatory && !present) {
            fail(nodePath, QStringLiteral("the node is mandatory"));
        } else if (node->kind == Kind::List || node->kind == Kind::LeafList) {
            qsizetype count = 0;
            for (const Member &member : members)
                count = member.node == node ? member.value.toArray().size() : count;
            if (static_cast<quint64>(count) < node->minimum)
                fail(nodePath, QStringLiteral("at least %1 entries are needed").arg(QString::number(node->minimum)));
            if (node->maximum && static_cast<quint64>(count) > node->maximum)
                fail(nodePath, QStringLiteral("at most %1 entries are allowed").arg(QString::number(node->maximum)));
        } else if (node->kind == Kind::Container && !node->presence && !present) {
            checkRequired(node, {}, nodePath); // it exists by itself, and may need something
        }
    }
}

// ---- XML

bool parseElements(const QByteArray &xml, std::vector<Element> *elements, QString *error) {
    QByteArray text = xml.trimmed();
    if (text.startsWith("<?xml"))
        text.remove(0, text.indexOf("?>") + 2);
    QXmlStreamReader reader("<x>" + text + "</x>");
    Element top;
    std::vector<Element *> stack;
    constexpr std::size_t MaximumDepth = 256; // what comes later is recursive
    while (!reader.atEnd()) {
        switch (reader.readNext()) {
        case QXmlStreamReader::StartElement: {
            if (stack.size() > MaximumDepth) {
                reader.raiseError(QStringLiteral("the elements are nested too deeply"));
                break;
            }
            Element element;
            element.name = reader.name().toString();
            element.namespaceUri = reader.namespaceUri().toString();
            if (!stack.empty())
                element.prefixes = stack.back()->prefixes;
            const auto declarations = reader.namespaceDeclarations();
            for (const auto &declaration : declarations)
                element.prefixes.insert(declaration.prefix().toString(), declaration.namespaceUri().toString());
            const auto attributes = reader.attributes();
            for (const auto &attribute : attributes)
                element.attributes.append(
                    {{attribute.namespaceUri().toString(), attribute.name().toString()}, attribute.value().toString()});
            if (stack.empty()) {
                top = std::move(element);
                stack.push_back(&top);
            } else {
                stack.back()->children.push_back(std::move(element));
                stack.push_back(&stack.back()->children.back());
            }
            break;
        }
        case QXmlStreamReader::EndElement:
            stack.pop_back();
            break;
        case QXmlStreamReader::Characters:
            if (!stack.empty())
                stack.back()->text += reader.text().toString();
            break;
        case QXmlStreamReader::DTD:
            reader.raiseError(QStringLiteral("a document type is not allowed"));
            break;
        default:
            break;
        }
    }
    if (!reader.hasError() && !top.text.trimmed().isEmpty())
        reader.raiseError(QStringLiteral("the data is not an XML element"));
    if (reader.hasError()) {
        *error = reader.errorString();
        return false;
    }
    *elements = std::move(top.children);
    return true;
}

void XmlWalker::fail(const QString &path, const QString &message) {
    if (error.isEmpty())
        error = QYangError(path, message).toString();
}

QJsonObject XmlWalker::annotations(const Element &element) const {
    QJsonObject result;
    for (const auto &attribute : element.attributes) {
        const QString module = m_schema.moduleOf(attribute.first.first);
        if (!module.isEmpty()) // attributes of XML itself, or of modules that are not loaded, say nothing here
            result.insert(module + QLatin1Char(':') + attribute.first.second, attribute.second);
    }
    return result;
}

QJsonObject XmlWalker::walkAnyData(const std::vector<Element> &elements, const QString &path) {
    // Data of loaded modules has its types; the rest is told by its shape alone.
    bool known = true;
    for (const Element &element : elements) {
        const QString module = m_schema.moduleOf(element.namespaceUri);
        const Node *node = module.isEmpty() ? nullptr : m_schema.root->dataChild(module, element.name);
        known = known && node && node->kind != Kind::Rpc;
    }
    return known ? walk(m_schema.root.get(), elements, path, QString()) : untyped(elements, QString());
}

QJsonObject XmlWalker::untyped(const std::vector<Element> &elements, const QString &outer) const {
    QMap<QString, QJsonArray> all;
    for (const Element &element : elements) {
        const bool same = element.namespaceUri == outer;
        const QString module = m_schema.moduleOf(element.namespaceUri);
        const QString name = same || module.isEmpty() ? element.name : module + QLatin1Char(':') + element.name;
        all[name].append(element.children.empty() ? QJsonValue(element.text)
                                                  : QJsonValue(untyped(element.children, element.namespaceUri)));
    }
    QJsonObject result;
    for (auto it = all.constBegin(); it != all.constEnd(); ++it)
        result.insert(it.key(), it.value().size() == 1 ? it.value().at(0) : QJsonValue(it.value()));
    return result;
}

QJsonObject XmlWalker::walk(const Node *parent, const std::vector<Element> &elements, const QString &path,
                            const QString &outer) {
    if (parent->kind == Kind::Root && elements.size() == 1) {
        const Element &only = elements.front();
        if (only.namespaceUri == RestconfNamespace && only.name == L1("data"))
            return QJsonObject{{L1("ietf-restconf:data"), walk(parent, only.children, path, QString())}};
        if (only.namespaceUri == NetconfNamespace && (only.name == L1("data") || only.name == L1("config")))
            return walk(parent, only.children, path, QString());
    }
    QJsonObject result;
    QMap<QString, QJsonArray> lists;
    for (const Element &element : elements) {
        const QString module = m_schema.moduleOf(element.namespaceUri);
        const Node *node = module.isEmpty() ? nullptr : parent->dataChild(module, element.name);
        if (!node || node->kind == Kind::Rpc) {
            fail(childPath(path, element.name),
                 QStringLiteral("there is no such node in the schema (namespace %1)").arg(element.namespaceUri));
            continue;
        }
        const QString name = module == outer ? node->name : module + QLatin1Char(':') + node->name;
        const QString here = childPath(path, name);
        const QJsonObject notes = annotations(element);
        QJsonValue value;
        switch (node->kind) {
        case Kind::Leaf:
        case Kind::LeafList: {
            if (!element.children.empty())
                fail(here, QStringLiteral("a leaf has no elements"));
            const QString reason = toJsonValue(m_schema, node, node->type, element, &value);
            if (!reason.isEmpty() && !(notes.contains(L1("ietf-netconf:operation")) && element.text.isEmpty()))
                fail(here, reason);
            if (node->kind == Kind::Leaf && !notes.isEmpty()) {
                result.insert(QLatin1Char('@') + name, notes);
            } else if (node->kind == Kind::LeafList) {
                const QString key = QLatin1Char('@') + name;
                if (!notes.isEmpty() || lists.contains(key)) {
                    QJsonArray &all = lists[key];
                    while (all.size() < lists.value(name).size())
                        all.append(QJsonValue());
                    all.append(notes.isEmpty() ? QJsonValue() : QJsonValue(notes));
                }
            }
            break;
        }
        case Kind::AnyXml:
            // Any XML may be here, and the schema says nothing about it.
            if (element.children.empty())
                value = element.text;
            else
                value = untyped(element.children, element.namespaceUri);
            break;
        default: {
            QJsonObject object = node->kind == Kind::AnyData ? walkAnyData(element.children, here)
                                                             : walk(node, element.children, here, node->module);
            if (!notes.isEmpty())
                object.insert(L1("@"), notes);
            value = object;
            break;
        }
        }
        if (node->kind == Kind::List || node->kind == Kind::LeafList)
            lists[name].append(value);
        else if (result.contains(name))
            fail(here, QStringLiteral("the node is there twice"));
        else
            result.insert(name, value);
    }
    for (auto it = lists.constBegin(); it != lists.constEnd(); ++it)
        result.insert(it.key(), it.value());
    return result;
}

} // namespace QtYangPrivate
