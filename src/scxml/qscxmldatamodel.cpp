// MIT License - see LICENSE
#include <QRegularExpression>
#include <QScxmlDataModel>
#include <QScxmlNullDataModel>
#include <QScxmlStateMachine>

/*!
    \class QScxmlDataModel
    \inmodule NtScxml
    \since 5.7
    \brief The QScxmlDataModel class is the base class of the data models of SCXML state machines.

    The data model evaluates the expressions of an SCXML document: the conditions of transitions, the values
    of \c{<data>}, \c{<assign>}, \c{<log>} and \c{<send>}, and \c{<script>}. The document chooses it with the
    \c datamodel attribute of \c{<scxml>}: \c null (the default) gives a QScxmlNullDataModel and
    \c ecmascript a QScxmlEcmaScriptDataModel.

    \differences
    The functions take the text of the expression instead of an evaluator identifier of compiled tables:
    Nt reads SCXML documents at run time and has no \c qscxmlc. evaluateAssignment(), evaluateInitialization()
    and evaluateForeach() take the location, the identifier and the loop variables they need. There is no
    \c createScxmlDataModel() and no C++ data model.
    \enddifferences

    \sa QScxmlStateMachine::dataModel()
*/

/*!
    \class QScxmlDataModel::ForeachLoopBody
    \inmodule NtScxml
    \brief The ForeachLoopBody class is the body of a \c{<foreach>} loop.

    \differences
    None.
    \enddifferences

    \sa QScxmlDataModel::evaluateForeach()
*/

/*!
    Destroys the loop body.
*/
QScxmlDataModel::ForeachLoopBody::~ForeachLoopBody() = default;

/*!
    Constructs a data model with the given \a parent.
*/
QScxmlDataModel::QScxmlDataModel(QObject *parent) : QObject(parent) {}

/*!
    Destroys the data model.
*/
QScxmlDataModel::~QScxmlDataModel() = default;

/*!
    Gives the data model to \a stateMachine. A data model can be used by one machine only, and only before it
    starts.

    \sa stateMachine()
*/
void QScxmlDataModel::setStateMachine(QScxmlStateMachine *stateMachine) {
    if (m_stateMachine == stateMachine)
        return;
    m_stateMachine = stateMachine;
    emit stateMachineChanged(stateMachine);
}

/*!
    \fn bool QScxmlDataModel::setup(const QVariantMap &initialDataValues)

    Sets the data model up before the state machine starts, with \a initialDataValues, the values that replace those
    of \c{<data>} elements of the same names. Returns \c false if it could not.
*/

/*!
    Returns the state machine that uses the data model.
*/
QScxmlStateMachine *QScxmlDataModel::stateMachine() const { return m_stateMachine; }

/*!
    \class QScxmlNullDataModel
    \inmodule NtScxml
    \since 5.7
    \brief The QScxmlNullDataModel class is the null data model of SCXML.

    The null data model has no data. The only conditions it evaluates are calls of \c In() with the
    identifier of a state, in single or double quotes, such as \c{cond="In('heating')"}; every other expression
    is an error.

    \differences
    None.
    \enddifferences

    \sa QScxmlEcmaScriptDataModel
*/

/*!
    Constructs a null data model with the given \a parent.
*/
QScxmlNullDataModel::QScxmlNullDataModel(QObject *parent) : QScxmlDataModel(parent) {}

/*!
    Destroys the data model.
*/
QScxmlNullDataModel::~QScxmlNullDataModel() = default;

/*!
    \reimp

    There is nothing to set up; \a initialDataValues is not used.
*/
bool QScxmlNullDataModel::setup(const QVariantMap &initialDataValues) {
    (void)initialDataValues;
    return true;
}

/*!
    \reimp

    Fails: the null data model has no expressions. \a expr is not evaluated and \a ok is set to \c false.
*/
QString QScxmlNullDataModel::evaluateToString(const QString &expr, bool *ok) {
    (void)expr;
    *ok = false;
    return QString();
}

/*!
    \reimp

    Evaluates \a expr, which must be a call of \c In(), and sets \a ok to \c false if it is anything else.
*/
bool QScxmlNullDataModel::evaluateToBool(const QString &expr, bool *ok) {
    static const QRegularExpression in(QStringLiteral("^\\s*In\\(\\s*(['\"])([^'\"]*)\\1\\s*\\)\\s*$"));
    const QRegularExpressionMatch match = in.match(expr);
    if (!match.hasMatch()) {
        *ok = false;
        return false;
    }
    *ok = true;
    QScxmlStateMachine *machine = stateMachine();
    return machine && machine->isActive(match.captured(2));
}

/*!
    \reimp

    Fails: the null data model has no expressions. \a expr is not evaluated and \a ok is set to \c false.
*/
QVariant QScxmlNullDataModel::evaluateToVariant(const QString &expr, bool *ok) {
    (void)expr;
    *ok = false;
    return QVariant();
}

/*!
    \reimp

    Fails: the null data model has no scripts. \a script is not run and \a ok is set to \c false.
*/
void QScxmlNullDataModel::evaluateToVoid(const QString &script, bool *ok) {
    (void)script;
    *ok = false;
}

/*!
    \reimp

    Fails: the null data model has no locations. Nothing is assigned to \a location from \a expr, and \a ok is
    set to \c false.
*/
void QScxmlNullDataModel::evaluateAssignment(const QString &location, const QString &expr, bool *ok) {
    (void)location;
    (void)expr;
    *ok = false;
}

/*!
    \reimp

    Fails: the null data model has no data. \a id is not initialized from \a expr, and \a ok is set to
    \c false.
*/
void QScxmlNullDataModel::evaluateInitialization(const QString &id, const QString &expr, bool *ok) {
    (void)id;
    (void)expr;
    *ok = false;
}

/*!
    \reimp

    Fails: the null data model has no collections. \a body is not run for \a array, \a item and \a index, and
    \a ok is set to \c false.
*/
void QScxmlNullDataModel::evaluateForeach(const QString &array, const QString &item, const QString &index, bool *ok,
                                          ForeachLoopBody *body) {
    (void)array;
    (void)item;
    (void)index;
    (void)body;
    *ok = false;
}

/*!
    \reimp

    Does nothing with \a event: the null data model has no \c _event.
*/
void QScxmlNullDataModel::setScxmlEvent(const QScxmlEvent &event) { (void)event; }

/*!
    \reimp

    Returns an invalid variant: there is no data item \a name.
*/
QVariant QScxmlNullDataModel::scxmlProperty(const QString &name) const {
    (void)name;
    return QVariant();
}

/*!
    \reimp

    Returns \c false: there is no data item \a name.
*/
bool QScxmlNullDataModel::hasScxmlProperty(const QString &name) const {
    (void)name;
    return false;
}

/*!
    \reimp

    Returns \c false: \a name cannot be set to \a value; \a context is not used.
*/
bool QScxmlNullDataModel::setScxmlProperty(const QString &name, const QVariant &value, const QString &context) {
    (void)name;
    (void)value;
    (void)context;
    return false;
}

#include "moc_qscxmldatamodel.cpp"     // NOLINT(bugprone-suspicious-include): generated by ntmoc
#include "moc_qscxmlnulldatamodel.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
