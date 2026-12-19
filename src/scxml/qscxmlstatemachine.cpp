// MIT License - see LICENSE
#include "qscxmlstatemachine_p.h"

#include "qstatemachine_p.h"

#include <QFile>
#include <QRegularExpression>
#include <QScxmlEcmaScriptDataModel>
#include <QScxmlNullDataModel>
#include <QTimer>
#include <QXmlStreamReader>

#include <atomic>
#include <cmath>

/*!
    \module NtScxml
    \title Nt SCXML C++ Classes
    \brief State machines written in SCXML, read at run time.
    \cmaketarget Nt::Scxml

    Nt SCXML reads W3C SCXML documents with QScxmlStateMachine::fromFile() and runs them on Nt State Machine, with
    the null data model or the ECMAScript data model of Nt Qml's JavaScript engine.

    See \l{Using Nt State Machine and Nt SCXML} for a walk through.
*/

using namespace QtScxmlPrivate;

namespace {

const QString &scxmlProcessorType() {
    static const QString type = QStringLiteral("http://www.w3.org/TR/scxml/#SCXMLEventProcessor");
    return type;
}

QStringList splitTokens(const QString &text) {
    static const QRegularExpression space(QStringLiteral("\\s+"));
    return text.split(space, Qt::SkipEmptyParts);
}

QString attribute(const QXmlStreamReader &reader, const char *name) {
    return reader.attributes().value(QString::fromLatin1(name)).toString();
}

// A CSS2 time, as the delay of <send> is written: "500ms", "1.5s" or a number of milliseconds.
int parseDelay(const QString &text, bool *ok) {
    const QString t = text.trimmed();
    *ok = true;
    if (t.isEmpty())
        return 0;
    double factor = 1.0;
    QString number = t;
    if (t.endsWith(QStringLiteral("ms"))) {
        number = t.left(t.size() - 2);
    } else if (t.endsWith(QLatin1Char('s'))) {
        number = t.left(t.size() - 1);
        factor = 1000.0;
    }
    const double value = number.trimmed().toDouble(ok);
    if (!*ok || value < 0) {
        *ok = false;
        return 0;
    }
    return static_cast<int>(std::lround(value * factor));
}

QString quoted(const QString &text) {
    QString escaped = text;
    escaped.replace(QLatin1Char('\\'), QStringLiteral("\\\\")).replace(QLatin1Char('"'), QStringLiteral("\\\""));
    return QLatin1Char('"') + escaped + QLatin1Char('"');
}

std::atomic<int> g_sessionCounter{0};

} // namespace

// ---------------------------------------------------------------------------------------------------------------
// The states, transitions and machine of the tree

QEvent::Type QtScxmlPrivate::EventWrapper::type() {
    static const auto t = static_cast<QEvent::Type>(QEvent::registerEventType());
    return t;
}

bool QtScxmlPrivate::eventMatches(const QStringList &descriptors, const QString &name) {
    for (QString d : descriptors) {
        if (d == QStringLiteral("*"))
            return true;
        if (d.endsWith(QStringLiteral(".*")))
            d.chop(2);
        while (d.endsWith(QLatin1Char('.')))
            d.chop(1);
        if (d.isEmpty())
            continue;
        if (name == d || name.startsWith(d + QLatin1Char('.')))
            return true;
    }
    return false;
}

void QtScxmlPrivate::State::onEntry(QEvent *event) {
    (void)event;
    if (m_d->lateBinding && !dataInitialized) {
        dataInitialized = true;
        m_d->initializeData(data);
    }
    for (const Block &block : std::as_const(onEntryBlocks))
        m_d->execute(block);
}

void QtScxmlPrivate::State::onExit(QEvent *event) {
    (void)event;
    for (const Block &block : std::as_const(onExitBlocks))
        m_d->execute(block);
}

void QtScxmlPrivate::FinalState::onEntry(QEvent *event) {
    (void)event;
    for (const Block &block : std::as_const(onEntryBlocks))
        m_d->execute(block);
    m_d->finalStateEntered(this);
}

void QtScxmlPrivate::FinalState::onExit(QEvent *event) {
    (void)event;
    for (const Block &block : std::as_const(onExitBlocks))
        m_d->execute(block);
}

bool QtScxmlPrivate::Transition::eventTest(QEvent *event) {
    if (events.isEmpty()) {
        if (event)
            return false;
    } else {
        if (!event || event->type() != EventWrapper::type())
            return false;
        if (!eventMatches(events, static_cast<EventWrapper *>(event)->event.name()))
            return false;
    }
    return cond.isEmpty() || m_d->evaluateCondition(cond);
}

void QtScxmlPrivate::Transition::onTransition(QEvent *event) {
    (void)event;
    m_d->execute(content);
}

void QtScxmlPrivate::Machine::beginSelectTransitions(QEvent *event) {
    if (event && event->type() == EventWrapper::type() && m_d->dataModel)
        m_d->dataModel->setScxmlEvent(static_cast<EventWrapper *>(event)->event);
}

// ---------------------------------------------------------------------------------------------------------------
// Reading the document

QScxmlStateMachinePrivate::QScxmlStateMachinePrivate(QScxmlStateMachine *machineInterface) : q(machineInterface) {}

void QScxmlStateMachinePrivate::addError(const QXmlStreamReader &reader, const QString &description) {
    errors.append(QScxmlError(fileName, static_cast<int>(reader.lineNumber()), static_cast<int>(reader.columnNumber()),
                              description));
}

void QScxmlStateMachinePrivate::skipElement(QXmlStreamReader &reader) { reader.skipCurrentElement(); }

void QScxmlStateMachinePrivate::registerId(QXmlStreamReader &reader, const QString &id, QAbstractState *state) {
    if (id.isEmpty())
        return;
    if (statesById.contains(id)) {
        addError(reader, QStringLiteral("state with id '%1' already exists").arg(id));
        return;
    }
    statesById.insert(id, state);
    stateOrder.append(id);
    state->setObjectName(id);
}

void QScxmlStateMachinePrivate::parse(QXmlStreamReader &reader) {
    if (reader.readNextStartElement()) {
        if (reader.name() == QStringLiteral("scxml"))
            parseScxml(reader);
        else
            addError(reader, QStringLiteral("unexpected element %1, expected <scxml>").arg(reader.name().toString()));
    }
    if (reader.hasError())
        addError(reader, reader.errorString());
    else if (statesById.isEmpty() && machine->children().isEmpty() && errors.isEmpty())
        addError(reader, QStringLiteral("the document has no states"));
    if (errors.isEmpty())
        resolve();
}

void QScxmlStateMachinePrivate::parseScxml(QXmlStreamReader &reader) {
    name = attribute(reader, "name");
    dataModelType = attribute(reader, "datamodel");
    if (dataModelType.isEmpty())
        dataModelType = QStringLiteral("null");
    if (dataModelType != QStringLiteral("null") && dataModelType != QStringLiteral("ecmascript"))
        addError(reader, QStringLiteral("unsupported data model '%1'").arg(dataModelType));
    const QString binding = attribute(reader, "binding");
    lateBinding = binding == QStringLiteral("late");
    if (!binding.isEmpty() && binding != QStringLiteral("late") && binding != QStringLiteral("early"))
        addError(reader, QStringLiteral("invalid binding '%1'").arg(binding));
    const QString version = attribute(reader, "version");
    if (!version.isEmpty() && version != QStringLiteral("1.0"))
        addError(reader, QStringLiteral("unsupported SCXML version '%1'").arg(version));
    PendingInitial initial;
    initial.state = machine;
    initial.ids = splitTokens(attribute(reader, "initial"));
    initial.line = static_cast<int>(reader.lineNumber());
    initial.column = static_cast<int>(reader.columnNumber());
    while (reader.readNextStartElement()) {
        const QStringView element = reader.name();
        if (element == QStringLiteral("state") || element == QStringLiteral("parallel") ||
            element == QStringLiteral("final")) {
            parseChildState(reader, machine);
        } else if (element == QStringLiteral("datamodel")) {
            QList<Data> data;
            parseDataModel(reader, data);
            rootData.append(data);
            allData.append(data);
        } else if (element == QStringLiteral("script")) {
            Instruction script;
            if (parseInstruction(reader, script))
                scripts.append(Block{script});
        } else {
            addError(reader, QStringLiteral("unexpected element <%1> in <scxml>").arg(element.toString()));
            skipElement(reader);
        }
    }
    pendingInitials.append(initial);
}

QAbstractState *QScxmlStateMachinePrivate::parseChildState(QXmlStreamReader &reader, QState *parent) {
    const QStringView element = reader.name();
    const QString id = attribute(reader, "id");
    if (element == QStringLiteral("state") || element == QStringLiteral("parallel")) {
        const bool parallel = element == QStringLiteral("parallel");
        auto *state = new State(this, parallel ? QState::ParallelStates : QState::ExclusiveStates, parent);
        registerId(reader, id, state);
        PendingInitial initial;
        initial.state = state;
        initial.ids = splitTokens(attribute(reader, "initial"));
        initial.line = static_cast<int>(reader.lineNumber());
        initial.column = static_cast<int>(reader.columnNumber());
        if (parallel && !initial.ids.isEmpty())
            addError(reader, QStringLiteral("<parallel> cannot have an initial attribute"));
        parseStateContent(reader, state, parallel);
        if (!parallel) {
            // An <initial> child was turned into a transition of the pending entry; see parseStateContent().
            for (PendingInitial &p : pendingInitials) {
                if (p.state == state && p.ids.isEmpty() && p.transition) {
                    initial.transition = p.transition;
                    initial.ids = p.transition->targetIds;
                }
            }
            pendingInitials.erase(std::remove_if(pendingInitials.begin(), pendingInitials.end(),
                                                 [state](const PendingInitial &p) { return p.state == state; }),
                                  pendingInitials.end());
            pendingInitials.append(initial);
        }
        return state;
    }
    if (element == QStringLiteral("final")) {
        auto *state = new FinalState(this, parent);
        registerId(reader, id, state);
        while (reader.readNextStartElement()) {
            const QStringView child = reader.name();
            if (child == QStringLiteral("onentry"))
                state->onEntryBlocks.append(parseBlock(reader));
            else if (child == QStringLiteral("onexit"))
                state->onExitBlocks.append(parseBlock(reader));
            else if (child == QStringLiteral("donedata"))
                parseDoneData(reader, state->doneData);
            else {
                addError(reader, QStringLiteral("unexpected element <%1> in <final>").arg(child.toString()));
                skipElement(reader);
            }
        }
        return state;
    }
    if (element == QStringLiteral("history")) {
        const QString type = attribute(reader, "type");
        if (!type.isEmpty() && type != QStringLiteral("shallow") && type != QStringLiteral("deep"))
            addError(reader, QStringLiteral("invalid history type '%1'").arg(type));
        auto *history = new QHistoryState(
            type == QStringLiteral("deep") ? QHistoryState::DeepHistory : QHistoryState::ShallowHistory, parent);
        registerId(reader, id, history);
        while (reader.readNextStartElement()) {
            if (reader.name() == QStringLiteral("transition")) {
                auto *t = new Transition(this);
                t->targetIds = splitTokens(attribute(reader, "target"));
                t->content = parseBlock(reader);
                history->setDefaultTransition(t);
                transitions.append(t);
            } else {
                addError(reader, QStringLiteral("unexpected element <%1> in <history>").arg(reader.name().toString()));
                skipElement(reader);
            }
        }
        return history;
    }
    addError(reader, QStringLiteral("unexpected element <%1>").arg(element.toString()));
    skipElement(reader);
    return nullptr;
}

void QScxmlStateMachinePrivate::parseStateContent(QXmlStreamReader &reader, QState *state, bool parallel) {
    auto *s = static_cast<State *>(state);
    while (reader.readNextStartElement()) {
        const QStringView element = reader.name();
        if (element == QStringLiteral("state") || element == QStringLiteral("parallel") ||
            element == QStringLiteral("final") || element == QStringLiteral("history")) {
            parseChildState(reader, state);
        } else if (element == QStringLiteral("transition")) {
            parseTransition(reader, state);
        } else if (element == QStringLiteral("onentry")) {
            s->onEntryBlocks.append(parseBlock(reader));
        } else if (element == QStringLiteral("onexit")) {
            s->onExitBlocks.append(parseBlock(reader));
        } else if (element == QStringLiteral("datamodel")) {
            QList<Data> data;
            parseDataModel(reader, data);
            s->data.append(data);
            allData.append(data);
        } else if (element == QStringLiteral("initial") && !parallel) {
            Transition *t = nullptr;
            while (reader.readNextStartElement()) {
                if (reader.name() == QStringLiteral("transition") && !t) {
                    t = new Transition(this);
                    t->targetIds = splitTokens(attribute(reader, "target"));
                    t->content = parseBlock(reader);
                } else {
                    addError(reader, QStringLiteral("<initial> must hold one <transition>"));
                    skipElement(reader);
                }
            }
            if (!t) {
                addError(reader, QStringLiteral("<initial> must hold one <transition>"));
                continue;
            }
            PendingInitial initial;
            initial.state = state;
            initial.transition = t;
            initial.line = static_cast<int>(reader.lineNumber());
            initial.column = static_cast<int>(reader.columnNumber());
            pendingInitials.append(initial);
        } else if (element == QStringLiteral("invoke")) {
            addError(reader, QStringLiteral("<invoke> is not supported"));
            skipElement(reader);
        } else {
            addError(reader, QStringLiteral("unexpected element <%1>").arg(element.toString()));
            skipElement(reader);
        }
    }
}

QtScxmlPrivate::Transition *QScxmlStateMachinePrivate::parseTransition(QXmlStreamReader &reader, QState *source) {
    auto *t = new Transition(this);
    t->events = splitTokens(attribute(reader, "event"));
    t->cond = attribute(reader, "cond");
    t->targetIds = splitTokens(attribute(reader, "target"));
    const QString type = attribute(reader, "type");
    if (type == QStringLiteral("internal"))
        t->setTransitionType(QAbstractTransition::InternalTransition);
    else if (!type.isEmpty() && type != QStringLiteral("external"))
        addError(reader, QStringLiteral("invalid transition type '%1'").arg(type));
    if (!t->cond.isEmpty() && dataModelType == QStringLiteral("null") &&
        !t->cond.trimmed().startsWith(QStringLiteral("In(")))
        addError(reader, QStringLiteral("the null data model only evaluates In() in conditions"));
    t->setParent(source);
    t->content = parseBlock(reader);
    transitions.append(t);
    return t;
}

QtScxmlPrivate::Block QScxmlStateMachinePrivate::parseBlock(QXmlStreamReader &reader) {
    Block block;
    while (reader.readNextStartElement()) {
        Instruction instruction;
        if (parseInstruction(reader, instruction))
            block.append(instruction);
    }
    return block;
}

bool QScxmlStateMachinePrivate::parseInstruction(QXmlStreamReader &reader, Instruction &instruction) {
    const QString element = reader.name().toString();
    for (const QXmlStreamAttribute &a : reader.attributes())
        instruction.attributes.insert(a.name().toString(), a.value().toString());
    if (element == QStringLiteral("raise")) {
        instruction.kind = Instruction::Raise;
        if (!instruction.attributes.contains(QStringLiteral("event")))
            addError(reader, QStringLiteral("<raise> needs an event attribute"));
        skipElement(reader);
    } else if (element == QStringLiteral("send")) {
        instruction.kind = Instruction::Send;
        parseParamOrContent(reader, instruction.params, instruction.hasContent, instruction.contentExpr,
                            instruction.text);
    } else if (element == QStringLiteral("log")) {
        instruction.kind = Instruction::Log;
        skipElement(reader);
    } else if (element == QStringLiteral("assign")) {
        instruction.kind = Instruction::Assign;
        if (!instruction.attributes.contains(QStringLiteral("location")))
            addError(reader, QStringLiteral("<assign> needs a location attribute"));
        instruction.text = reader.readElementText(QXmlStreamReader::IncludeChildElements).trimmed();
    } else if (element == QStringLiteral("cancel")) {
        instruction.kind = Instruction::Cancel;
        skipElement(reader);
    } else if (element == QStringLiteral("script")) {
        instruction.kind = Instruction::Script;
        if (instruction.attributes.contains(QStringLiteral("src")))
            addError(reader, QStringLiteral("the src attribute of <script> is not supported"));
        instruction.text = reader.readElementText(QXmlStreamReader::IncludeChildElements);
    } else if (element == QStringLiteral("if")) {
        instruction.kind = Instruction::If;
        instruction.branches.append({instruction.attributes.value(QStringLiteral("cond")), {}});
        while (reader.readNextStartElement()) {
            const QStringView child = reader.name();
            if (child == QStringLiteral("elseif")) {
                instruction.branches.append({attribute(reader, "cond"), {}});
                skipElement(reader);
            } else if (child == QStringLiteral("else")) {
                instruction.branches.append({QString(), {}});
                skipElement(reader);
            } else {
                Instruction inner;
                if (parseInstruction(reader, inner))
                    instruction.branches.last().body.append(inner);
            }
        }
    } else if (element == QStringLiteral("foreach")) {
        instruction.kind = Instruction::Foreach;
        if (!instruction.attributes.contains(QStringLiteral("array")) ||
            !instruction.attributes.contains(QStringLiteral("item")))
            addError(reader, QStringLiteral("<foreach> needs array and item attributes"));
        instruction.body = parseBlock(reader);
    } else {
        addError(reader, QStringLiteral("unsupported executable content <%1>").arg(element));
        skipElement(reader);
        return false;
    }
    return true;
}

void QScxmlStateMachinePrivate::parseDataModel(QXmlStreamReader &reader, QList<Data> &data) {
    while (reader.readNextStartElement()) {
        if (reader.name() != QStringLiteral("data")) {
            addError(reader, QStringLiteral("unexpected element <%1> in <datamodel>").arg(reader.name().toString()));
            skipElement(reader);
            continue;
        }
        Data item;
        item.id = attribute(reader, "id");
        item.expr = attribute(reader, "expr");
        if (item.id.isEmpty())
            addError(reader, QStringLiteral("<data> needs an id"));
        if (reader.attributes().hasAttribute(QStringLiteral("src")))
            addError(reader, QStringLiteral("the src attribute of <data> is not supported"));
        const QString text = reader.readElementText(QXmlStreamReader::IncludeChildElements).trimmed();
        if (item.expr.isEmpty())
            item.expr = text;
        if (dataModelType == QStringLiteral("null"))
            addError(reader, QStringLiteral("the null data model has no <data>"));
        data.append(item);
    }
}

void QScxmlStateMachinePrivate::parseDoneData(QXmlStreamReader &reader, DoneData &doneData) {
    doneData.present = true;
    parseParamOrContent(reader, doneData.params, doneData.hasContent, doneData.contentExpr, doneData.contentText);
}

void QScxmlStateMachinePrivate::parseParamOrContent(QXmlStreamReader &reader, QList<Param> &params, bool &hasContent,
                                                    QString &contentExpr, QString &contentText) {
    while (reader.readNextStartElement()) {
        const QStringView element = reader.name();
        if (element == QStringLiteral("param")) {
            Param p;
            p.name = attribute(reader, "name");
            p.expr = attribute(reader, "expr");
            p.location = attribute(reader, "location");
            if (p.name.isEmpty())
                addError(reader, QStringLiteral("<param> needs a name"));
            params.append(p);
            skipElement(reader);
        } else if (element == QStringLiteral("content")) {
            hasContent = true;
            contentExpr = attribute(reader, "expr");
            contentText = reader.readElementText(QXmlStreamReader::IncludeChildElements).trimmed();
        } else {
            addError(reader, QStringLiteral("unexpected element <%1>").arg(element.toString()));
            skipElement(reader);
        }
    }
}

void QScxmlStateMachinePrivate::resolve() {
    for (Transition *t : std::as_const(transitions)) {
        QList<QAbstractState *> targets;
        for (const QString &id : std::as_const(t->targetIds)) {
            QAbstractState *target = statesById.value(id);
            if (!target) {
                errors.append(QScxmlError(fileName, -1, -1, QStringLiteral("unknown state '%1' in target").arg(id)));
                continue;
            }
            targets.append(target);
        }
        t->setTargetStates(targets);
    }
    for (const PendingInitial &p : std::as_const(pendingInitials)) {
        bool hasChildren = false;
        for (QObject *child : p.state->children())
            if (qobject_cast<QAbstractState *>(child) && !qobject_cast<QHistoryState *>(child))
                hasChildren = true;
        if (!hasChildren) {
            if (!p.ids.isEmpty() || p.transition)
                errors.append(QScxmlError(fileName, p.line, p.column,
                                          QStringLiteral("an atomic state cannot have an initial state")));
            delete p.transition;
            continue;
        }
        setInitial(p.state, p.transition ? p.transition->targetIds : p.ids, p.transition);
    }
}

void QScxmlStateMachinePrivate::setInitial(QState *state, const QStringList &ids, Transition *initialTransition) {
    QList<QAbstractState *> targets;
    for (const QString &id : ids) {
        QAbstractState *target = statesById.value(id);
        if (!target) {
            errors.append(QScxmlError(fileName, -1, -1, QStringLiteral("unknown initial state '%1'").arg(id)));
            delete initialTransition;
            return;
        }
        bool descendant = false;
        for (QObject *p = target->parent(); p; p = p->parent())
            if (p == state)
                descendant = true;
        if (!descendant) {
            errors.append(QScxmlError(fileName, -1, -1,
                                      QStringLiteral("initial state '%1' is not a descendant of its state").arg(id)));
            delete initialTransition;
            return;
        }
        targets.append(target);
    }
    if (targets.isEmpty()) {
        for (QObject *child : state->children()) {
            auto *s = qobject_cast<QAbstractState *>(child);
            if (s && !qobject_cast<QHistoryState *>(s)) {
                targets.append(s);
                break;
            }
        }
    }
    const bool simple = targets.size() == 1 && targets.first()->parent() == state &&
                        !qobject_cast<QHistoryState *>(targets.first()) &&
                        (!initialTransition || initialTransition->content.isEmpty());
    if (simple) {
        state->setInitialState(targets.first());
        delete initialTransition;
        return;
    }
    // A made-up initial state, left at once by an eventless transition to the real targets.
    auto *hidden = new State(this, QState::ExclusiveStates, state);
    hidden->hidden = true;
    Transition *t = initialTransition ? initialTransition : new Transition(this);
    t->setParent(hidden);
    t->setTargetStates(targets);
    state->setInitialState(hidden);
}

// ---------------------------------------------------------------------------------------------------------------
// Running the document

bool QScxmlStateMachinePrivate::evaluateCondition(const QString &cond) {
    if (!dataModel)
        return false;
    bool ok = true;
    const bool value = dataModel->evaluateToBool(cond, &ok);
    if (!ok) {
        raiseError(QStringLiteral("error.execution"),
                   QStringLiteral("the condition '%1' could not be evaluated").arg(cond));
        return false;
    }
    return value;
}

void QScxmlStateMachinePrivate::initializeData(const QList<Data> &data) {
    if (!dataModel)
        return;
    for (const Data &item : data) {
        bool ok = true;
        dataModel->evaluateInitialization(item.id, item.expr, &ok);
        if (!ok)
            raiseError(QStringLiteral("error.execution"),
                       QStringLiteral("the data item '%1' could not be initialized").arg(item.id));
    }
}

bool QScxmlStateMachinePrivate::execute(const Block &block) {
    for (const Instruction &instruction : block)
        if (!executeInstruction(instruction))
            return false;
    return true;
}

namespace {

class LoopBody : public QScxmlDataModel::ForeachLoopBody {
public:
    LoopBody(QScxmlStateMachinePrivate *d, const Block &block) : m_d(d), m_block(block) {}
    void run(bool *ok) override {
        *ok = m_d->execute(m_block);
        if (!*ok)
            failedInside = true;
    }
    bool failedInside = false;

private:
    QScxmlStateMachinePrivate *m_d;
    const Block &m_block;
};

} // namespace

bool QScxmlStateMachinePrivate::executeInstruction(const Instruction &instruction) {
    const auto attr = [&instruction](const char *key) {
        return instruction.attributes.value(QString::fromLatin1(key));
    };
    bool ok = true;
    switch (instruction.kind) {
    case Instruction::Raise:
        raise(attr("event"));
        return true;
    case Instruction::Send:
        return executeSend(instruction);
    case Instruction::Log: {
        QString value;
        const QString expr = attr("expr");
        if (!expr.isEmpty() && dataModel)
            value = dataModel->evaluateToString(expr, &ok);
        if (!ok) {
            raiseError(QStringLiteral("error.execution"),
                       QStringLiteral("the expression '%1' of <log> failed").arg(expr));
            return false;
        }
        emit q->log(attr("label"), value);
        return true;
    }
    case Instruction::Assign: {
        const QString expr = instruction.attributes.contains(QStringLiteral("expr")) ? attr("expr") : instruction.text;
        if (dataModel)
            dataModel->evaluateAssignment(attr("location"), expr, &ok);
        else
            ok = false;
        if (!ok) {
            raiseError(QStringLiteral("error.execution"),
                       QStringLiteral("the assignment to '%1' failed").arg(attr("location")));
            return false;
        }
        return true;
    }
    case Instruction::Cancel: {
        QString id = attr("sendid");
        if (instruction.attributes.contains(QStringLiteral("sendidexpr")) && dataModel)
            id = dataModel->evaluateToString(attr("sendidexpr"), &ok);
        if (!ok) {
            raiseError(QStringLiteral("error.execution"), QStringLiteral("the sendidexpr of <cancel> failed"));
            return false;
        }
        q->cancelDelayedEvent(id);
        return true;
    }
    case Instruction::If:
        for (const Instruction::Branch &branch : instruction.branches) {
            if (branch.cond.isEmpty() || evaluateCondition(branch.cond))
                return execute(branch.body);
        }
        return true;
    case Instruction::Foreach: {
        if (!dataModel)
            return false;
        LoopBody body(this, instruction.body);
        dataModel->evaluateForeach(attr("array"), attr("item"), attr("index"), &ok, &body);
        if (!ok && !body.failedInside)
            raiseError(QStringLiteral("error.execution"),
                       QStringLiteral("<foreach> over '%1' failed").arg(attr("array")));
        return ok;
    }
    case Instruction::Script:
        if (dataModel)
            dataModel->evaluateToVoid(instruction.text, &ok);
        else
            ok = false;
        if (!ok) {
            raiseError(QStringLiteral("error.execution"), QStringLiteral("the script failed"));
            return false;
        }
        return true;
    }
    return true;
}

QVariant QScxmlStateMachinePrivate::evaluateData(const QList<Param> &params, const QString &namelist, bool hasContent,
                                                 const QString &contentExpr, const QString &contentText, bool *ok) {
    *ok = true;
    if (hasContent) {
        if (contentExpr.isEmpty())
            return contentText;
        return dataModel ? dataModel->evaluateToVariant(contentExpr, ok) : QVariant();
    }
    QVariantMap map;
    for (const QString &location : splitTokens(namelist)) {
        const QVariant value = dataModel ? dataModel->evaluateToVariant(location, ok) : QVariant();
        if (!*ok)
            return QVariant();
        map.insert(location, value);
    }
    for (const Param &p : params) {
        const QString expr = p.expr.isEmpty() ? p.location : p.expr;
        const QVariant value = dataModel ? dataModel->evaluateToVariant(expr, ok) : QVariant();
        if (!*ok)
            return QVariant();
        map.insert(p.name, value);
    }
    return map.isEmpty() ? QVariant() : QVariant(map);
}

bool QScxmlStateMachinePrivate::executeSend(const Instruction &instruction) {
    const auto attr = [&instruction](const char *key) {
        return instruction.attributes.value(QString::fromLatin1(key));
    };
    const auto has = [&instruction](const char *key) {
        return instruction.attributes.contains(QString::fromLatin1(key));
    };
    bool ok = true;
    const auto fail = [this](const QString &message) {
        raiseError(QStringLiteral("error.execution"), message);
        return false;
    };
    QString eventName = attr("event");
    if (has("eventexpr") && dataModel)
        eventName = dataModel->evaluateToString(attr("eventexpr"), &ok);
    if (!ok)
        return fail(QStringLiteral("the eventexpr of <send> failed"));
    QString target = attr("target");
    if (has("targetexpr") && dataModel)
        target = dataModel->evaluateToString(attr("targetexpr"), &ok);
    if (!ok)
        return fail(QStringLiteral("the targetexpr of <send> failed"));
    QString type = attr("type");
    if (has("typeexpr") && dataModel)
        type = dataModel->evaluateToString(attr("typeexpr"), &ok);
    if (!ok)
        return fail(QStringLiteral("the typeexpr of <send> failed"));
    QString sendId = attr("id");
    if (has("idlocation")) {
        sendId = QStringLiteral("send_%1_%2").arg(sessionId).arg(++sendCounter);
        if (dataModel)
            dataModel->evaluateAssignment(attr("idlocation"), quoted(sendId), &ok);
        if (!ok || !dataModel)
            return fail(QStringLiteral("the idlocation of <send> could not be assigned"));
    }
    QString delayText = attr("delay");
    if (has("delayexpr") && dataModel)
        delayText = dataModel->evaluateToString(attr("delayexpr"), &ok);
    if (!ok)
        return fail(QStringLiteral("the delayexpr of <send> failed"));
    const int delay = parseDelay(delayText, &ok);
    if (!ok)
        return fail(QStringLiteral("invalid delay '%1' in <send>").arg(delayText));
    const QVariant data = evaluateData(instruction.params, attr("namelist"), instruction.hasContent,
                                       instruction.contentExpr, instruction.text, &ok);
    if (!ok)
        return fail(QStringLiteral("the data of <send> could not be evaluated"));

    QScxmlEvent event;
    event.setName(eventName);
    event.setEventType(QScxmlEvent::ExternalEvent);
    event.setSendId(sendId);
    event.setOrigin(QStringLiteral("#_scxml_") + sessionId);
    event.setOriginType(scxmlProcessorType());
    event.setData(data);

    if (type == QStringLiteral("qt:signal")) {
        if (delay <= 0) {
            dispatchSignalEvent(event);
            return true;
        }
        auto *timer = new QTimer(q);
        timer->setSingleShot(true);
        QObject::connect(timer, &QTimer::timeout, q, [this, event, timer] {
            delayedSignals.remove(event.sendId());
            timer->deleteLater();
            dispatchSignalEvent(event);
        });
        if (!sendId.isEmpty())
            delayedSignals.insert(sendId, timer);
        timer->start(delay);
        return true;
    }
    if (!type.isEmpty() && type != scxmlProcessorType() && type != QStringLiteral("scxml"))
        return fail(QStringLiteral("unsupported event processor type '%1'").arg(type));
    if (target.isEmpty() || target == QStringLiteral("#_scxml_") + sessionId) {
        postToMachine(event, delay, false);
    } else if (target == QStringLiteral("#_internal")) {
        if (delay > 0)
            return fail(QStringLiteral("a <send> to #_internal cannot be delayed"));
        event.setEventType(QScxmlEvent::InternalEvent);
        postToMachine(event, 0, true);
    } else if (target == QStringLiteral("#_parent") || target.startsWith(QStringLiteral("#_scxml_"))) {
        raiseError(QStringLiteral("error.communication"), QStringLiteral("there is no session '%1'").arg(target));
    } else {
        return fail(QStringLiteral("unsupported target '%1'").arg(target));
    }
    return true;
}

void QScxmlStateMachinePrivate::postToMachine(const QScxmlEvent &event, int delay, bool internal) {
    QStateMachinePrivate *md = QStateMachinePrivate::get(machine);
    if (md->runState == QStateMachinePrivate::NotRunning) {
        if (event.isErrorEvent())
            pendingErrors.append(event);
        else
            qWarning("QScxmlStateMachine: event '%s' is dropped: the state machine is not running",
                     qPrintable(event.name()));
        return;
    }
    auto *wrapper = new EventWrapper(event);
    if (internal) {
        machine->postEvent(wrapper, QStateMachine::HighPriority);
    } else if (delay > 0) {
        const int id = machine->postDelayedEvent(wrapper, delay);
        if (id >= 0 && !event.sendId().isEmpty())
            delayedSends.insert(event.sendId(), id);
    } else {
        machine->postEvent(wrapper);
    }
}

void QScxmlStateMachinePrivate::raise(const QString &eventName, const QVariant &data, QScxmlEvent::EventType type) {
    QScxmlEvent event;
    event.setName(eventName);
    event.setEventType(type);
    event.setData(data);
    postToMachine(event, 0, true);
}

void QScxmlStateMachinePrivate::raiseError(const QString &eventName, const QString &message) {
    QScxmlEvent event;
    event.setName(eventName);
    event.setEventType(QScxmlEvent::PlatformEvent);
    event.setErrorMessage(message);
    postToMachine(event, 0, true);
}

bool QScxmlStateMachinePrivate::isInFinalState(const QAbstractState *state) const {
    const auto *s = qobject_cast<const QState *>(state);
    if (!s)
        return false;
    QList<QAbstractState *> children;
    for (QObject *child : s->children())
        if (auto *c = qobject_cast<QAbstractState *>(child); c && !qobject_cast<QHistoryState *>(c))
            children.append(c);
    if (children.isEmpty())
        return false;
    // The configuration, not active(): a state being entered is in the configuration before its onEntry().
    const QSet<QAbstractState *> &configuration = QStateMachinePrivate::get(machine)->configuration;
    if (s->childMode() == QState::ExclusiveStates)
        return std::any_of(children.cbegin(), children.cend(), [&configuration](QAbstractState *c) {
            return qobject_cast<QFinalState *>(c) && configuration.contains(c);
        });
    return std::all_of(children.cbegin(), children.cend(), [this](QAbstractState *c) { return isInFinalState(c); });
}

void QScxmlStateMachinePrivate::finalStateEntered(FinalState *state) {
    QState *parent = state->parentState();
    if (!parent || parent == machine)
        return; // a top-level final state: the machine finishes
    QVariant data;
    if (state->doneData.present) {
        bool ok = true;
        data = evaluateData(state->doneData.params, QString(), state->doneData.hasContent, state->doneData.contentExpr,
                            state->doneData.contentText, &ok);
        if (!ok)
            raiseError(QStringLiteral("error.execution"), QStringLiteral("the <donedata> could not be evaluated"));
    }
    raise(QStringLiteral("done.state.") + parent->objectName(), data, QScxmlEvent::PlatformEvent);
    QState *grandParent = parent->parentState();
    if (grandParent && grandParent != machine && grandParent->childMode() == QState::ParallelStates &&
        isInFinalState(grandParent))
        raise(QStringLiteral("done.state.") + grandParent->objectName(), QVariant(), QScxmlEvent::PlatformEvent);
}

void QScxmlStateMachinePrivate::dispatchSignalEvent(const QScxmlEvent &event) {
    const auto relaysNow = relays;
    for (const auto &relay : relaysNow)
        if (eventMatches(splitTokens(relay.first), event.name()))
            relay.second->occurred(event);
}

bool QScxmlStateMachinePrivate::isLeaf(const QAbstractState *state) const {
    for (QObject *child : state->children()) {
        auto *s = qobject_cast<QAbstractState *>(child);
        if (!s || qobject_cast<QHistoryState *>(s))
            continue;
        if (auto *st = dynamic_cast<State *>(s); st && st->hidden)
            continue;
        return false;
    }
    return true;
}

// ---------------------------------------------------------------------------------------------------------------
// QScxmlStateMachine

/*!
    \class QScxmlStateMachine
    \inmodule NtScxml
    \since 5.7
    \brief The QScxmlStateMachine class runs a state machine written in SCXML.

    A QScxmlStateMachine is read from a W3C SCXML document with fromFile() or fromData(); the document can
    be checked with parseErrors(). start() runs it, submitEvent() gives it events, and connectToState() and
    connectToEvent() tell the application what it does:

    \code
    QScxmlStateMachine *machine = QScxmlStateMachine::fromFile(QStringLiteral(":/trafficlight.scxml"));
    if (!machine->parseErrors().isEmpty())
        return 1;
    machine->connectToState(QStringLiteral("red"), [](bool active) { setRedLamp(active); });
    machine->start();
    machine->submitEvent(QStringLiteral("timer"));
    \endcode

    Inside, the document is a tree of Nt State Machine states and transitions run by a QStateMachine, whose
    algorithm is the one of the SCXML recommendation. The document supports \c{<state>}, \c{<parallel>},
    \c{<final>}, \c{<history>}, \c{<initial>}, \c{<transition>} (with \c event, \c cond, \c target and
    \c type), \c{<onentry>}, \c{<onexit>}, \c{<datamodel>} and \c{<data>}, \c{<donedata>}, and the executable
    content \c{<raise>}, \c{<send>}, \c{<log>}, \c{<assign>}, \c{<cancel>}, \c{<if>}, \c{<elseif>},
    \c{<else>}, \c{<foreach>} and \c{<script>}, with the \c null and \c ecmascript data models and early or late
    binding.

    \differences
    There is no \c{<invoke>}, no \c src attribute on \c{<data>} and \c{<script>}, and no \c qscxmlc: documents
    are read at run time only, so there is no \c QScxmlCompiler, \c QScxmlTableData or C++ data model, and no
    QML types. \c{<send>} reaches this session (\c{#_internal} or \c{#_scxml_} and its session identifier) and
    \c{qt:signal}; other targets raise an error. The content of the transition of a \c{<history>} is not run.
    An initial state that is not a direct child, or several of them, is entered through a hidden state that
    an eventless transition leaves at once. Events submitted before start() are dropped.
    \enddifferences

    \sa QScxmlEvent, QScxmlDataModel, QStateMachine
*/

QScxmlStateMachine::QScxmlStateMachine(QObject *parent)
    : QObject(parent), d(std::make_unique<QScxmlStateMachinePrivate>(this)) {
    qRegisterMetaType<QScxmlEvent>();
    d->sessionId = QStringLiteral("session%1").arg(++g_sessionCounter);
    d->machine = new Machine(d.get(), this);
    QObject::connect(d->machine, &QStateMachine::runningChanged, this,
                     [this](bool running) { emit runningChanged(running); });
    QObject::connect(d->machine, &QStateMachine::finished, this, [this] { emit finished(); });
    QObject::connect(d->machine, &QStateMachine::started, this, [this] {
        const QList<QScxmlEvent> pending = std::exchange(d->pendingErrors, {});
        for (const QScxmlEvent &event : pending)
            d->postToMachine(event, 0, true);
    });
    QStateMachinePrivate::get(d->machine)->stableStateHook = [this] { emit reachedStableState(); };
}

/*!
    Destroys the state machine.
*/
QScxmlStateMachine::~QScxmlStateMachine() {
    delete d->machine;
    d->machine = nullptr;
    d->ownedDataModel.reset();
}

/*!
    Reads the SCXML document in the file \a fileName and returns a new state machine for it, which the caller
    owns. If the file cannot be read or the document has errors, parseErrors() lists them and the machine
    does not start.

    \sa fromData()
*/
QScxmlStateMachine *QScxmlStateMachine::fromFile(const QString &fileName) {
    QFile file(fileName);
    if (!file.open(QIODevice::ReadOnly)) {
        auto *machine = new QScxmlStateMachine;
        machine->d->fileName = fileName;
        machine->d->errors.append(
            QScxmlError(fileName, -1, -1, QStringLiteral("cannot open the file: %1").arg(file.errorString())));
        machine->d->ownedDataModel = std::make_unique<QScxmlNullDataModel>();
        machine->setDataModel(machine->d->ownedDataModel.get());
        return machine;
    }
    return fromData(&file, fileName);
}

/*!
    Reads an SCXML document from \a data and returns a new state machine for it, which the caller owns.
    \a fileName is used in the errors.

    \sa fromFile(), parseErrors()
*/
QScxmlStateMachine *QScxmlStateMachine::fromData(QIODevice *data, const QString &fileName) {
    auto *machine = new QScxmlStateMachine;
    machine->d->fileName = fileName;
    if (!data) {
        machine->d->errors.append(QScxmlError(fileName, -1, -1, QStringLiteral("no device to read from")));
        machine->d->ownedDataModel = std::make_unique<QScxmlNullDataModel>();
        machine->setDataModel(machine->d->ownedDataModel.get());
        return machine;
    }
    QXmlStreamReader reader(data);
    machine->d->parse(reader);
    if (machine->d->dataModelType == QStringLiteral("ecmascript"))
        machine->d->ownedDataModel = std::make_unique<QScxmlEcmaScriptDataModel>();
    else
        machine->d->ownedDataModel = std::make_unique<QScxmlNullDataModel>();
    machine->setDataModel(machine->d->ownedDataModel.get());
    return machine;
}

/*!
    Returns the errors found while reading the document. A machine with errors does not start.
*/
QList<QScxmlError> QScxmlStateMachine::parseErrors() const { return d->errors; }

/*!
    Returns the session identifier of the machine, unique in the application.
*/
QString QScxmlStateMachine::sessionId() const { return d->sessionId; }

/*!
    Returns \c false: Nt SCXML has no \c{<invoke>}.
*/
bool QScxmlStateMachine::isInvoked() const { return false; }

/*!
    Returns \c true if init() has run successfully.
*/
bool QScxmlStateMachine::isInitialized() const { return d->initialized; }

/*!
    Sets the data model of the machine to \a model. It must be done before the machine is initialized.

    \sa dataModel()
*/
void QScxmlStateMachine::setDataModel(QScxmlDataModel *model) {
    if (d->dataModel == model)
        return;
    if (d->initialized) {
        qWarning("QScxmlStateMachine::setDataModel: the machine is already initialized");
        return;
    }
    d->dataModel = model;
    if (model)
        model->setStateMachine(this);
    emit dataModelChanged(model);
}

/*!
    Returns the data model of the state machine.
*/
QScxmlDataModel *QScxmlStateMachine::dataModel() const { return d->dataModel.data(); }

/*!
    Returns \c true if the machine is running.
*/
bool QScxmlStateMachine::isRunning() const { return d->machine && d->machine->isRunning(); }

/*!
    Starts the machine if \a running is \c true and stops it otherwise.
*/
void QScxmlStateMachine::setRunning(bool running) {
    if (running)
        start();
    else
        stop();
}

/*!
    Returns the values that replace those of the \c{<data>} elements of the same names.
*/
QVariantMap QScxmlStateMachine::initialValues() { return d->initialValues; }

/*!
    Sets the initial values of the data to \a initialValues. They are used when the machine is initialized.

    \sa initialValues()
*/
void QScxmlStateMachine::setInitialValues(const QVariantMap &initialValues) {
    if (d->initialValues == initialValues)
        return;
    d->initialValues = initialValues;
    emit initialValuesChanged(initialValues);
}

/*!
    Returns the name of the machine, the \c name attribute of \c{<scxml>}.
*/
QString QScxmlStateMachine::name() const { return d->name; }

/*!
    Returns the identifiers of the states of the document, in document order. If \a compress is \c true, only
    the states without child states are listed.

    \sa activeStateNames()
*/
QStringList QScxmlStateMachine::stateNames(bool compress) const {
    QStringList names;
    for (const QString &id : std::as_const(d->stateOrder)) {
        QAbstractState *s = d->statesById.value(id);
        if (!s || qobject_cast<QHistoryState *>(s) || (compress && !d->isLeaf(s)))
            continue;
        names.append(id);
    }
    return names;
}

/*!
    Returns the identifiers of the active states, in document order. If \a compress is \c true, only the active
    states without child states are listed.

    \sa isActive()
*/
QStringList QScxmlStateMachine::activeStateNames(bool compress) const {
    QStringList names;
    for (const QString &id : std::as_const(d->stateOrder)) {
        QAbstractState *s = d->statesById.value(id);
        if (!s || !s->active() || (compress && !d->isLeaf(s)))
            continue;
        names.append(id);
    }
    return names;
}

/*!
    Returns \c true if the state \a scxmlStateName is active.
*/
bool QScxmlStateMachine::isActive(const QString &scxmlStateName) const {
    QAbstractState *s = d->statesById.value(scxmlStateName);
    return s && s->active();
}

QAbstractState *QScxmlStateMachine::stateObject(const QString &scxmlStateName) const {
    QAbstractState *s = d->statesById.value(scxmlStateName);
    if (!s)
        qWarning("QScxmlStateMachine: no state '%s'", qPrintable(scxmlStateName));
    return s;
}

QtPrivate::ScxmlEventRelay *QScxmlStateMachine::eventRelay(const QString &scxmlEventSpec) {
    for (const auto &relay : std::as_const(d->relays))
        if (relay.first == scxmlEventSpec)
            return relay.second;
    auto *relay = new QtPrivate::ScxmlEventRelay(this);
    d->relays.append({scxmlEventSpec, relay});
    return relay;
}

/*!
    Connects the activity of the state \a scxmlStateName to \a method of \a receiver, given as \c SLOT()
    writes it, with the connection \a type. The method is called with \c true when the state becomes active and
    \c false when it stops being active. Returns the connection, which is invalid if there is no such state.
*/
QMetaObject::Connection QScxmlStateMachine::connectToState(const QString &scxmlStateName, const QObject *receiver,
                                                           const char *method, Qt::ConnectionType type) {
    QAbstractState *state = stateObject(scxmlStateName);
    if (!state)
        return QMetaObject::Connection();
    return QObject::connect(state, SIGNAL(activeChanged(bool)), receiver, method, type);
}

/*!
    Connects the events that match \a scxmlEventSpec and that the machine sends with
    \c{<send type="qt:signal">} to \a method of \a receiver, given as \c SLOT() writes it, with the connection
    \a type. The method may take a \c{const QScxmlEvent &} or nothing. A specification is a list of event
    descriptors separated by spaces, as in the \c event attribute of a transition.
*/
QMetaObject::Connection QScxmlStateMachine::connectToEvent(const QString &scxmlEventSpec, const QObject *receiver,
                                                           const char *method, Qt::ConnectionType type) {
    if (!receiver || !method)
        return QMetaObject::Connection();
    QByteArray signature(method);
    if (!signature.isEmpty() && signature.at(0) >= '0' && signature.at(0) <= '9')
        signature.remove(0, 1);
    const qsizetype open = signature.indexOf('(');
    const QByteArray name = open < 0 ? signature : signature.left(open);
    const bool takesEvent = open >= 0 && signature.indexOf(')') > open + 1;
    QPointer<QObject> target(const_cast<QObject *>(receiver));
    return QObject::connect(
        eventRelay(scxmlEventSpec), &QtPrivate::ScxmlEventRelay::occurred, receiver,
        [target, name, takesEvent](const QScxmlEvent &event) {
            if (!target)
                return;
            if (takesEvent)
                QMetaObject::invokeMethod(target.data(), name.constData(), Qt::DirectConnection,
                                          Q_ARG(QScxmlEvent, event));
            else
                QMetaObject::invokeMethod(target.data(), name.constData(), Qt::DirectConnection);
        },
        type);
}

/*!
    Submits \a event to the machine, which takes ownership of it. An event with a delay is delivered after it;
    one whose type is not set is an external event.

    \sa cancelDelayedEvent()
*/
void QScxmlStateMachine::submitEvent(QScxmlEvent *event) {
    if (!event)
        return;
    const QScxmlEvent copy = *event;
    delete event;
    d->postToMachine(copy, copy.delay(), copy.eventType() == QScxmlEvent::InternalEvent);
}

/*!
    Submits an external event named \a eventName.
*/
void QScxmlStateMachine::submitEvent(const QString &eventName) { submitEvent(eventName, QVariant()); }

/*!
    Submits an external event named \a eventName with \a data.
*/
void QScxmlStateMachine::submitEvent(const QString &eventName, const QVariant &data) {
    auto *event = new QScxmlEvent;
    event->setName(eventName);
    event->setData(data);
    submitEvent(event);
}

/*!
    Cancels the delayed event whose send identifier is \a sendId, if it has not been delivered yet.
*/
void QScxmlStateMachine::cancelDelayedEvent(const QString &sendId) {
    auto it = d->delayedSends.find(sendId);
    if (it != d->delayedSends.end()) {
        d->machine->cancelDelayedEvent(it.value());
        d->delayedSends.erase(it);
    }
    if (QPointer<QTimer> timer = d->delayedSignals.take(sendId)) {
        timer->stop();
        timer->deleteLater();
    }
}

/*!
    Returns \c true if \c{<send>} can deliver events to \a target: \c{#_internal} and \c{#_scxml_} followed by
    the session identifier of this machine.
*/
bool QScxmlStateMachine::isDispatchableTarget(const QString &target) const {
    return target == QStringLiteral("#_internal") || target == QStringLiteral("#_scxml_") + d->sessionId;
}

/*!
    Sets up the data model and initializes the data: all of it with early binding, the top-level data with
    late binding. Runs the top-level \c{<script>} elements. Returns \c false if the document has errors or
    there is no data model. start() calls it.
*/
bool QScxmlStateMachine::init() {
    if (d->initialized)
        return true;
    if (!d->errors.isEmpty() || !d->dataModel)
        return false;
    if (!d->dataModel->setup(d->initialValues))
        return false;
    d->initializeData(d->lateBinding ? d->rootData : d->allData);
    for (const QtScxmlPrivate::Block &block : std::as_const(d->scripts))
        d->execute(block);
    d->initialized = true;
    emit initializedChanged(true);
    return true;
}

/*!
    Initializes the machine if needed and starts it from the event loop. A document with errors does not
    start.

    \sa stop(), isRunning()
*/
void QScxmlStateMachine::start() {
    if (!d->errors.isEmpty()) {
        qWarning("QScxmlStateMachine::start: the document has errors; refusing to start");
        return;
    }
    if (!init()) {
        qWarning("QScxmlStateMachine::start: the machine could not be initialized");
        return;
    }
    d->machine->start();
}

/*!
    Stops the machine from the event loop.

    \sa start()
*/
void QScxmlStateMachine::stop() {
    if (d->machine)
        d->machine->stop();
}

#include "moc_qscxmlstatemachine.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
