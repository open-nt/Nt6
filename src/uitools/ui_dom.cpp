// MIT License - see LICENSE
#include "ui_dom_p.h"

#include <QtCore/qbuffer.h>
#include <QtCore/qxmlstream.h>

namespace QtUiPrivate {

bool DomNode::hasAttribute(const QString &name) const {
    for (const auto &a : attributes)
        if (a.first == name)
            return true;
    return false;
}

QString DomNode::attribute(const QString &name, const QString &fallback) const {
    for (const auto &a : attributes)
        if (a.first == name)
            return a.second;
    return fallback;
}

void DomNode::setAttribute(const QString &name, const QString &value) {
    for (auto &a : attributes)
        if (a.first == name) {
            a.second = value;
            return;
        }
    attributes.append({name, value});
}

const DomNode *DomNode::child(const QString &name) const {
    for (const auto &c : children)
        if (c->tag == name)
            return c.get();
    return nullptr;
}

DomNode *DomNode::child(const QString &name) {
    for (const auto &c : children)
        if (c->tag == name)
            return c.get();
    return nullptr;
}

QList<const DomNode *> DomNode::childrenNamed(const QString &name) const {
    QList<const DomNode *> list;
    for (const auto &c : children)
        if (c->tag == name)
            list.append(c.get());
    return list;
}

DomNode *DomNode::append(const QString &name, const QString &content) {
    auto node = std::make_shared<DomNode>();
    node->tag = name;
    node->text = content;
    children.append(node);
    return node.get();
}

DomPtr readUi(QIODevice *device, QString *error) {
    QXmlStreamReader xml(device);
    DomPtr root;
    QList<DomNode *> stack;
    while (!xml.atEnd()) {
        switch (xml.readNext()) {
        case QXmlStreamReader::StartElement: {
            auto node = std::make_shared<DomNode>();
            node->tag = xml.name().toString();
            const QXmlStreamAttributes attrs = xml.attributes();
            for (const QXmlStreamAttribute &a : attrs)
                node->attributes.append({a.name().toString(), a.value().toString()});
            if (stack.isEmpty()) {
                if (node->tag != QLatin1String("ui")) {
                    if (error)
                        *error = QStringLiteral("line %1: the root element is <%2>, not <ui>")
                                     .arg(xml.lineNumber())
                                     .arg(node->tag);
                    return nullptr;
                }
                root = node;
            } else {
                stack.last()->children.append(node);
            }
            stack.append(node.get());
            break;
        }
        case QXmlStreamReader::EndElement:
            if (!stack.isEmpty())
                stack.removeLast();
            break;
        case QXmlStreamReader::Characters:
            // Text is kept unless it is the white space between elements (an element with children has no text).
            if (!stack.isEmpty() && (!xml.isWhitespace() || stack.last()->children.isEmpty()))
                stack.last()->text += xml.text().toString();
            break;
        default:
            break;
        }
    }
    if (xml.hasError()) {
        if (error)
            *error = QStringLiteral("line %1: %2").arg(xml.lineNumber()).arg(xml.errorString());
        return nullptr;
    }
    if (!root) {
        if (error)
            *error = QStringLiteral("the document is empty");
        return nullptr;
    }
    return root;
}

static void writeNode(QXmlStreamWriter &xml, const DomNode &node) {
    xml.writeStartElement(node.tag);
    for (const auto &a : node.attributes)
        xml.writeAttribute(a.first, a.second);
    if (node.children.isEmpty()) {
        if (!node.text.isEmpty())
            xml.writeCharacters(node.text);
    } else {
        for (const auto &c : node.children)
            writeNode(xml, *c);
    }
    xml.writeEndElement();
}

bool writeUi(const DomNode &root, QIODevice *device) {
    QXmlStreamWriter xml(device);
    xml.setAutoFormatting(true);
    xml.setAutoFormattingIndent(1);
    xml.writeStartDocument(QStringLiteral("1.0"));
    writeNode(xml, root);
    xml.writeEndDocument();
    return !xml.hasError();
}

QByteArray writeUi(const DomNode &root) {
    QBuffer buffer;
    buffer.open(QIODevice::WriteOnly);
    writeUi(root, &buffer);
    return buffer.data();
}

DomValue readValue(const DomNode &property) {
    DomValue v;
    if (property.children.isEmpty())
        return v;
    const DomNode &n = *property.children.first();
    v.node = &n;
    const QString &t = n.tag;
    auto num = [&](const char *name) {
        const DomNode *c = n.child(QLatin1String(name));
        return c ? c->text.toDouble() : 0.0;
    };
    if (t == QLatin1String("string") || t == QLatin1String("cstring")) {
        v.kind = DomValue::String;
        v.text = n.text;
        v.notr = n.attribute(QStringLiteral("notr")) == QLatin1String("true");
        v.comment = n.attribute(QStringLiteral("comment"));
        v.extraComment = n.attribute(QStringLiteral("extracomment"));
        v.id = n.attribute(QStringLiteral("id"));
        if (t == QLatin1String("cstring"))
            v.notr = true;
    } else if (t == QLatin1String("bool")) {
        v.kind = DomValue::Bool;
        v.number = n.text.trimmed() == QLatin1String("true") ? 1 : 0;
    } else if (t == QLatin1String("number") || t == QLatin1String("longlong") || t == QLatin1String("uint") ||
               t == QLatin1String("ulonglong")) {
        v.kind = DomValue::Number;
        v.number = n.text.trimmed().toDouble();
        v.text = n.text.trimmed();
    } else if (t == QLatin1String("double") || t == QLatin1String("float")) {
        v.kind = DomValue::Double;
        v.number = n.text.trimmed().toDouble();
    } else if (t == QLatin1String("enum")) {
        v.kind = DomValue::Enum;
        v.text = n.text.trimmed();
    } else if (t == QLatin1String("set")) {
        v.kind = DomValue::Set;
        v.text = n.text.trimmed();
    } else if (t == QLatin1String("rect") || t == QLatin1String("rectf")) {
        v.kind = DomValue::Rect;
        v.x = num("x");
        v.y = num("y");
        v.w = num("width");
        v.h = num("height");
    } else if (t == QLatin1String("size") || t == QLatin1String("sizef")) {
        v.kind = DomValue::Size;
        v.w = num("width");
        v.h = num("height");
    } else if (t == QLatin1String("point") || t == QLatin1String("pointf")) {
        v.kind = DomValue::Point;
        v.x = num("x");
        v.y = num("y");
    } else if (t == QLatin1String("sizepolicy")) {
        v.kind = DomValue::SizePolicy;
        // <sizepolicy hsizetype="Expanding" vsizetype="Fixed"><horstretch>0</horstretch>...: the policies are
        // attributes, by name or by number, and the values of QSizePolicy::Policy.
        auto element = [&](const char *name) {
            const DomNode *c = n.child(QLatin1String(name));
            return c ? c->text.trimmed().toInt() : 0;
        };
        auto policy = [&](const char *name) {
            const QString a = n.attribute(QLatin1String(name));
            static const char *const names[] = {"Fixed",     "Minimum", "Maximum", "Preferred", "MinimumExpanding",
                                                "Expanding", "Ignored"};
            static const int values[] = {0, 1, 4, 5, 3, 7, 13};
            for (int i = 0; i < 7; ++i)
                if (a == QLatin1String(names[i]))
                    return values[i];
            return a.toInt();
        };
        v.hsizetype = policy("hsizetype");
        v.vsizetype = policy("vsizetype");
        v.horstretch = element("horstretch");
        v.verstretch = element("verstretch");
    } else if (t == QLatin1String("color")) {
        v.kind = DomValue::Color;
        v.r = int(num("red"));
        v.g = int(num("green"));
        v.b = int(num("blue"));
        v.a = n.attribute(QStringLiteral("alpha")).isEmpty() ? 255 : n.attribute(QStringLiteral("alpha")).toInt();
        if (const DomNode *r = n.child(QStringLiteral("red")))
            v.r = r->text.toInt();
    } else {
        v.kind = DomValue::Other;
        v.text = n.text;
    }
    return v;
}

DomPtr cloneNode(const DomNode &node) {
    auto copy = std::make_shared<DomNode>();
    copy->tag = node.tag;
    copy->attributes = node.attributes;
    copy->text = node.text;
    for (const auto &c : node.children)
        copy->children.append(cloneNode(*c));
    return copy;
}

} // namespace QtUiPrivate
