// MIT License - see LICENSE
#include "qyangschema_p.h"

#include <QtYang/qyangcontext.h>

using namespace QtYangPrivate;

namespace {

// `number`, which was multiplied by ten to the power of `fractionDigits`, as YANG writes it.
QString toText(const Number &number, int fractionDigits) {
    QString text = QString::number(number.magnitude);
    if (fractionDigits > 0) {
        text = text.rightJustified(fractionDigits + 1, QLatin1Char('0'));
        text.insert(text.size() - fractionDigits, QLatin1Char('.'));
        while (text.endsWith(QLatin1Char('0')) && text.at(text.size() - 2) != QLatin1Char('.'))
            text.chop(1);
    }
    return number.negative && number.magnitude > 0 ? QLatin1Char('-') + text : text;
}

} // namespace

/*!
    \class QYangNode
    \inmodule NtYang
    \since 6.6
    \brief The QYangNode class describes a node of a YANG schema, such as a list or a leaf.

    With it an application can show or edit data whose modules it does not know: QYangContext::node() returns a node,
    and dataChildren() leads to those below it. A form for the settings of an interface, for example, is made of its
    leaves:

    \code
    const QYangNode interface = yang.node("ietf-interfaces:interfaces/interface");
    for (const QYangNode &node : interface.dataChildren()) {
        if (!node.isConfig() || node.kind() != QYangNode::Leaf)
            continue;
        if (node.valueType() == QYangNode::Boolean)
            addCheckBox(node.name(), node.description());
        else if (node.valueType() == QYangNode::Enumeration)
            addComboBox(node.name(), node.valueNames());
        else
            addLineEdit(node.name(), node.description());
    }
    \endcode

    A node is a small value that can be copied. It stays usable when the context changes or is destroyed, but then
    belongs to the old schema, and is not equal to a node of the new one.

    \differences
    This class is part of Nt only; Qt has no YANG support.
    \enddifferences

    \sa QYangContext::node()
*/

/*!
    \enum QYangNode::Kind

    This enum says which statement of YANG defines the node.

    \value Invalid There is no node.
    \value Root The top of the schema, above the nodes of all modules.
    \value Container A \c container.
    \value List A \c list, whose entries have keys().
    \value Leaf A \c leaf, which has one value.
    \value LeafList A \c leaf-list, which has any number of values.
    \value Choice A \c choice, of which the data has the nodes of one case. It is not a node of the data itself.
    \value Case A \c case of a choice. It is not a node of the data itself.
    \value AnyData An \c anydata, which holds any nodes.
    \value AnyXml An \c anyxml, which holds anything.
    \value Rpc An operation: an \c rpc or an \c action.
    \value Input The parameters of an operation.
    \value Output The results of an operation.
    \value Notification A \c notification.
*/

/*!
    \enum QYangNode::ValueType

    This enum says which built-in type the value of a leaf has. A type that a module defines counts as the built-in one
    that it is made from.

    \value NoValue The node is not a leaf or a leaf-list.
    \value Binary Bytes, in base64.
    \value Bits Any of the names in valueNames(), with spaces between them.
    \value Boolean \c true or \c false.
    \value Decimal64 A number with up to fractionDigits() digits after the point.
    \value Empty No value; the leaf is there or not.
    \value Enumeration One of the names in valueNames().
    \value IdentityRef An identity; see QYangContext::identities().
    \value InstanceIdentifier The path of a node of the data.
    \value Int8 An integer of 8 bits.
    \value Int16 An integer of 16 bits.
    \value Int32 An integer of 32 bits.
    \value Int64 An integer of 64 bits.
    \value Uint8 An unsigned integer of 8 bits.
    \value Uint16 An unsigned integer of 16 bits.
    \value Uint32 An unsigned integer of 32 bits.
    \value Uint64 An unsigned integer of 64 bits.
    \value LeafRef The value of another leaf; see QYangContext::leafrefTarget().
    \value String Text.
    \value Union A value of any of several types.
*/

/*!
    \fn QYangNode::QYangNode()

    Constructs a node that is not valid.
*/

/*!
    \fn bool QYangNode::isValid() const

    Returns \c true if this is a node of a schema.
*/

/*!
    Returns what the node is.
*/
QYangNode::Kind QYangNode::kind() const {
    if (!d)
        return Invalid;
    switch (d->kind) {
    case QtYangPrivate::Kind::Root:
        return Root;
    case QtYangPrivate::Kind::Container:
        return Container;
    case QtYangPrivate::Kind::List:
        return List;
    case QtYangPrivate::Kind::Leaf:
        return Leaf;
    case QtYangPrivate::Kind::LeafList:
        return LeafList;
    case QtYangPrivate::Kind::Choice:
        return Choice;
    case QtYangPrivate::Kind::Case:
        return Case;
    case QtYangPrivate::Kind::AnyData:
        return AnyData;
    case QtYangPrivate::Kind::AnyXml:
        return AnyXml;
    case QtYangPrivate::Kind::Rpc:
        return Rpc;
    case QtYangPrivate::Kind::Input:
        return Input;
    case QtYangPrivate::Kind::Output:
        return Output;
    case QtYangPrivate::Kind::Notification:
        return Notification;
    }
    return Invalid;
}

/*!
    Returns the name of the node, without its module.
*/
QString QYangNode::name() const { return d ? d->name : QString(); }

/*!
    Returns the name of the module that the node belongs to. A node that another module adds with \c augment belongs to
    that one.
*/
QString QYangNode::module() const { return d ? d->module : QString(); }

/*!
    Returns the path of the node in the style of RESTCONF, such as \c{ietf-interfaces:interfaces/interface/enabled}: the
    one that the functions of QYangContext take. A name has its module in front where that is not the one of the node
    above. Choices and cases are not part of a path; theirs is that of the node above them.
*/
QString QYangNode::path() const {
    QStringList steps;
    const Node *node = d.get();
    if (node && (node->kind == QtYangPrivate::Kind::Choice || node->kind == QtYangPrivate::Kind::Case))
        node = node->dataParent();
    for (; node && node->kind != QtYangPrivate::Kind::Root; node = node->dataParent()) {
        const Node *above = node->dataParent();
        const bool sameModule = above && above->module == node->module;
        steps.prepend(sameModule ? node->name : node->module + QLatin1Char(':') + node->name);
    }
    return steps.join(QLatin1Char('/'));
}

/*!
    Returns the description of the node for people, as it is in the module.
*/
QString QYangNode::description() const { return d ? d->description : QString(); }

/*!
    Returns the units of the value, such as \c seconds, or an empty string.
*/
QString QYangNode::units() const {
    if (!d)
        return QString();
    return d->units.isEmpty() && d->type ? d->type->units : d->units;
}

/*!
    Returns \c true if the node is configuration, and \c false if it is state, which only the device sets.
*/
bool QYangNode::isConfig() const { return d && d->config; }

/*!
    Returns \c true if the data must have the node when it has the one above.
*/
bool QYangNode::isMandatory() const { return d && (d->mandatory || isKey()); }

/*!
    Returns \c true if the node is a container that means something by being there, even when it is empty.
*/
bool QYangNode::isPresence() const { return d && d->presence; }

/*!
    Returns \c true if the node has a \c when condition, which decides whether the data can have it. Nt Yang does not
    evaluate the condition.
*/
bool QYangNode::isConditional() const { return d && d->conditional; }

/*!
    Returns \c true if the node is a key of the list that it is in.
*/
bool QYangNode::isKey() const { return d && d->parent && d->parent->keys.contains(d->name); }

/*!
    Returns the names of the leaves that identify an entry of a list, in their order.
*/
QStringList QYangNode::keys() const { return d ? d->keys : QStringList(); }

/*!
    Returns the fewest entries that a list or leaf-list must have.

    \sa maximumElements()
*/
quint64 QYangNode::minimumElements() const { return d ? d->minimum : 0; }

/*!
    Returns the most entries that a list or leaf-list can have, or 0 if there is no limit.

    \sa minimumElements()
*/
quint64 QYangNode::maximumElements() const { return d ? d->maximum : 0; }

/*!
    Returns the type of the value of a leaf or leaf-list.
*/
QYangNode::ValueType QYangNode::valueType() const {
    if (!d || !d->type)
        return NoValue;
    switch (d->type->base) {
    case Base::Binary:
        return Binary;
    case Base::Bits:
        return Bits;
    case Base::Boolean:
        return Boolean;
    case Base::Decimal64:
        return Decimal64;
    case Base::Empty:
        return Empty;
    case Base::Enumeration:
        return Enumeration;
    case Base::IdentityRef:
        return IdentityRef;
    case Base::InstanceIdentifier:
        return InstanceIdentifier;
    case Base::Int8:
        return Int8;
    case Base::Int16:
        return Int16;
    case Base::Int32:
        return Int32;
    case Base::Int64:
        return Int64;
    case Base::Uint8:
        return Uint8;
    case Base::Uint16:
        return Uint16;
    case Base::Uint32:
        return Uint32;
    case Base::Uint64:
        return Uint64;
    case Base::LeafRef:
        return LeafRef;
    case Base::String:
        return String;
    case Base::Union:
        return Union;
    }
    return NoValue;
}

/*!
    Returns the names that an enumeration or bits can have, in the order of the module.
*/
QStringList QYangNode::valueNames() const { return d && d->type ? d->type->names : QStringList(); }

/*!
    Returns the value that the device uses when the data has none, from the node or from its type. A leaf-list can have
    several, and most nodes have none.
*/
QStringList QYangNode::defaultValues() const {
    if (!d || !d->type)
        return QStringList();
    // A default of the type does not count for a node that has to be given.
    if (d->defaults.isEmpty() && !isMandatory() && !d->type->defaultValue.isNull())
        return QStringList(d->type->defaultValue);
    return d->defaults;
}

/*!
    Returns the smallest number that the type allows, or the smallest length of a string or binary value. The string is
    empty if the type sets no limit. A type can also leave out values in between; QYangContext::validate() knows them.

    \sa maximum()
*/
QString QYangNode::minimum() const {
    std::optional<Number> result;
    if (d && d->type) {
        for (const Ranges &ranges : d->type->ranges) {
            if (!ranges.isEmpty() && (!result || *result < ranges.first().first))
                result = ranges.first().first;
        }
    }
    return result ? toText(*result, d->type->fractionDigits) : QString();
}

/*!
    Returns the largest number that the type allows, or the largest length of a string or binary value. The string is
    empty if the type sets no limit.

    \sa minimum()
*/
QString QYangNode::maximum() const {
    std::optional<Number> result;
    if (d && d->type) {
        for (const Ranges &ranges : d->type->ranges) {
            if (!ranges.isEmpty() && (!result || ranges.last().second < *result))
                result = ranges.last().second;
        }
    }
    return result ? toText(*result, d->type->fractionDigits) : QString();
}

/*!
    Returns how many digits a Decimal64 can have after the point.
*/
int QYangNode::fractionDigits() const { return d && d->type ? d->type->fractionDigits : 0; }

QYangNode QYangNode::sibling(const Node *node) const {
    return node ? QYangNode(std::shared_ptr<const Node>(d, node)) : QYangNode();
}

/*!
    Returns the node above this one, which can be a choice or a case. That of the root is not valid.
*/
QYangNode QYangNode::parent() const { return d ? sibling(d->parent) : QYangNode(); }

/*!
    Returns the nodes directly below this one, choices and cases included, in the order of the module.

    \sa dataChildren()
*/
QList<QYangNode> QYangNode::children() const {
    QList<QYangNode> nodes;
    if (d) {
        for (const auto &child : d->children)
            nodes.append(sibling(child.get()));
    }
    return nodes;
}

/*!
    Returns the nodes that the data can have directly below this one: children(), with those of the cases in the place of
    choices.
*/
QList<QYangNode> QYangNode::dataChildren() const {
    QList<const Node *> found;
    if (d)
        d->appendDataChildren(&found);
    QList<QYangNode> nodes;
    for (const Node *node : std::as_const(found))
        nodes.append(sibling(node));
    return nodes;
}
