// MIT License - see LICENSE
#pragma once

// Nt SCXML reads an SCXML document into a tree of Nt State Machine states and transitions, and runs it with the
// QStateMachine of that module: its algorithm is the one of the SCXML recommendation. The executable content
// (<raise>, <send>, <log>, <assign>, <if>, <foreach>, <script>, <cancel>) is kept as a small tree and run by
// QScxmlStateMachinePrivate::execute() from the onEntry() and onExit() of the states and the onTransition() of
// the transitions.

#include <QFinalState>
#include <QHash>
#include <QHistoryState>
#include <QList>
#include <QPointer>
#include <QScxmlDataModel>
#include <QScxmlError>
#include <QScxmlEvent>
#include <QScxmlStateMachine>
#include <QState>
#include <QStateMachine>

#include <memory>

class QTimer;
class QXmlStreamReader;

namespace QtScxmlPrivate {

struct Param {
    QString name;
    QString expr;
    QString location;
};

struct Instruction {
    enum Kind { Raise, Send, Log, Assign, Cancel, If, Foreach, Script };
    Kind kind = Raise;
    QHash<QString, QString> attributes;
    QString text; // the text of <script>, of <assign>, or of the <content> of <send>
    bool hasContent = false;
    QString contentExpr;
    QList<Param> params;
    struct Branch {
        QString cond; // empty for <else>
        QList<Instruction> body;
    };
    QList<Branch> branches;  // <if>, <elseif> and <else>
    QList<Instruction> body; // <foreach>
};
using Block = QList<Instruction>;

struct Data {
    QString id;
    QString expr;
};

struct DoneData {
    bool present = false;
    bool hasContent = false;
    QString contentExpr;
    QString contentText;
    QList<Param> params;
};

class Machine;

// The QEvent that carries a QScxmlEvent through the QStateMachine.
class EventWrapper : public QEvent {
public:
    explicit EventWrapper(const QScxmlEvent &e) : QEvent(type()), event(e) {}
    static QEvent::Type type();
    QEvent *clone() const override { return new EventWrapper(event); }
    QScxmlEvent event;
};

class State : public QState {
public:
    State(QScxmlStateMachinePrivate *owner, ChildMode mode, QState *parent) : QState(mode, parent), m_d(owner) {}
    QList<Block> onEntryBlocks;
    QList<Block> onExitBlocks;
    QList<Data> data;
    bool dataInitialized = false;
    bool hidden = false; // the made-up initial state of a state whose initial target is not a child

protected:
    void onEntry(QEvent *event) override;
    void onExit(QEvent *event) override;

private:
    QScxmlStateMachinePrivate *m_d;
};

class FinalState : public QFinalState {
public:
    FinalState(QScxmlStateMachinePrivate *owner, QState *parent) : QFinalState(parent), m_d(owner) {}
    QList<Block> onEntryBlocks;
    QList<Block> onExitBlocks;
    DoneData doneData;

protected:
    void onEntry(QEvent *event) override;
    void onExit(QEvent *event) override;

private:
    QScxmlStateMachinePrivate *m_d;
};

class Transition : public QAbstractTransition {
public:
    explicit Transition(QScxmlStateMachinePrivate *owner) : m_d(owner) {}
    QStringList events; // empty: an eventless transition
    QString cond;
    Block content;
    QStringList targetIds;

protected:
    bool eventTest(QEvent *event) override;
    void onTransition(QEvent *event) override;

private:
    QScxmlStateMachinePrivate *m_d;
};

class Machine : public QStateMachine {
public:
    Machine(QScxmlStateMachinePrivate *owner, QObject *parent) : QStateMachine(parent), m_d(owner) {}
    QList<Block> onEntryBlocks;

protected:
    void beginSelectTransitions(QEvent *event) override;

private:
    QScxmlStateMachinePrivate *m_d;
};

bool eventMatches(const QStringList &descriptors, const QString &name);

} // namespace QtScxmlPrivate

class QScxmlStateMachinePrivate {
public:
    explicit QScxmlStateMachinePrivate(QScxmlStateMachine *q);

    // Reading the document.
    void parse(QXmlStreamReader &reader);
    void parseScxml(QXmlStreamReader &reader);
    void parseStateContent(QXmlStreamReader &reader, QState *state, bool parallel);
    QAbstractState *parseChildState(QXmlStreamReader &reader, QState *parent);
    QtScxmlPrivate::Transition *parseTransition(QXmlStreamReader &reader, QState *source);
    QtScxmlPrivate::Block parseBlock(QXmlStreamReader &reader);
    bool parseInstruction(QXmlStreamReader &reader, QtScxmlPrivate::Instruction &instruction);
    void parseDataModel(QXmlStreamReader &reader, QList<QtScxmlPrivate::Data> &data);
    void parseDoneData(QXmlStreamReader &reader, QtScxmlPrivate::DoneData &doneData);
    void parseParamOrContent(QXmlStreamReader &reader, QList<QtScxmlPrivate::Param> &params, bool &hasContent,
                             QString &contentExpr, QString &contentText);
    void skipElement(QXmlStreamReader &reader);
    void addError(const QXmlStreamReader &reader, const QString &description);
    void registerId(QXmlStreamReader &reader, const QString &id, QAbstractState *state);
    void resolve();
    void setInitial(QState *state, const QStringList &ids, QtScxmlPrivate::Transition *initialTransition);

    // Running it.
    bool execute(const QtScxmlPrivate::Block &block);
    bool executeInstruction(const QtScxmlPrivate::Instruction &instruction);
    bool executeSend(const QtScxmlPrivate::Instruction &instruction);
    QVariant evaluateData(const QList<QtScxmlPrivate::Param> &params, const QString &namelist, bool hasContent,
                          const QString &contentExpr, const QString &contentText, bool *ok);
    void raise(const QString &name, const QVariant &data = QVariant(),
               QScxmlEvent::EventType type = QScxmlEvent::InternalEvent);
    void raiseError(const QString &name, const QString &message);
    void postToMachine(const QScxmlEvent &event, int delay, bool internal);
    bool evaluateCondition(const QString &cond);
    void initializeData(const QList<QtScxmlPrivate::Data> &data);
    void finalStateEntered(QtScxmlPrivate::FinalState *state);
    bool isInFinalState(const QAbstractState *state) const;
    void dispatchSignalEvent(const QScxmlEvent &event);
    bool isLeaf(const QAbstractState *state) const;

    QScxmlStateMachine *q;
    QtScxmlPrivate::Machine *machine = nullptr;
    QList<QScxmlError> errors;
    QString fileName;
    QString name;
    QString sessionId;
    QString dataModelType;
    bool lateBinding = false;
    QPointer<QScxmlDataModel> dataModel;
    std::unique_ptr<QScxmlDataModel> ownedDataModel; // the data model that fromFile() and fromData() make
    QVariantMap initialValues;
    bool initialized = false;
    QList<QtScxmlPrivate::Data> rootData;
    QList<QtScxmlPrivate::Data> allData;
    QList<QtScxmlPrivate::Block> scripts;
    QHash<QString, QAbstractState *> statesById;
    QStringList stateOrder;
    QList<QtScxmlPrivate::Transition *> transitions;
    struct PendingInitial {
        QState *state = nullptr;
        QStringList ids;
        QtScxmlPrivate::Transition *transition = nullptr;
        int line = 0;
        int column = 0;
    };
    QList<PendingInitial> pendingInitials;
    QList<QPair<QString, QtPrivate::ScxmlEventRelay *>> relays;
    QHash<QString, int> delayedSends;
    QHash<QString, QPointer<QTimer>> delayedSignals;
    QList<QScxmlEvent> pendingErrors;
    int sendCounter = 0;
};
