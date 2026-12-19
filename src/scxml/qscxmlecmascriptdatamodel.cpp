// MIT License - see LICENSE
#include "qscxmlecmascripthelper_p.h"

#include <QJSEngine>
#include <QJSValue>
#include <QRegularExpression>
#include <QScxmlEcmaScriptDataModel>
#include <QScxmlStateMachine>

namespace {

bool isIdentifier(const QString &name) {
    static const QRegularExpression identifier(QStringLiteral("^[A-Za-z_$][A-Za-z0-9_$]*$"));
    return identifier.match(name).hasMatch();
}

QJSValue toScript(QJSEngine *engine, const QVariant &value) {
    switch (value.metaType().id()) {
    case QMetaType::UnknownType:
        return QJSValue(QJSValue::UndefinedValue);
    case QMetaType::Nullptr:
        return QJSValue(QJSValue::NullValue);
    case QMetaType::Bool:
        return QJSValue(value.toBool());
    case QMetaType::Int:
    case QMetaType::UInt:
    case QMetaType::Long:
    case QMetaType::ULong:
    case QMetaType::LongLong:
    case QMetaType::ULongLong:
    case QMetaType::Short:
    case QMetaType::UShort:
    case QMetaType::Double:
    case QMetaType::Float:
        return QJSValue(value.toDouble());
    case QMetaType::QString:
        return QJSValue(value.toString());
    case QMetaType::QStringList:
    case QMetaType::QVariantList: {
        const QVariantList list = value.toList();
        QJSValue array = engine->newArray(static_cast<uint>(list.size()));
        for (qsizetype i = 0; i < list.size(); ++i)
            array.setProperty(static_cast<quint32>(i), toScript(engine, list.at(i)));
        return array;
    }
    case QMetaType::QVariantMap: {
        const QVariantMap map = value.toMap();
        QJSValue object = engine->newObject();
        for (auto it = map.cbegin(); it != map.cend(); ++it)
            object.setProperty(it.key(), toScript(engine, it.value()));
        return object;
    }
    case QMetaType::QVariantHash: {
        const QVariantHash hash = value.toHash();
        QJSValue object = engine->newObject();
        for (auto it = hash.cbegin(); it != hash.cend(); ++it)
            object.setProperty(it.key(), toScript(engine, it.value()));
        return object;
    }
    default:
        break;
    }
    if (value.canConvert<QString>())
        return QJSValue(value.toString());
    return QJSValue(QJSValue::UndefinedValue);
}

} // namespace

/*!
    \class QScxmlEcmaScriptDataModel
    \inmodule NtScxml
    \since 5.7
    \brief The QScxmlEcmaScriptDataModel class is the ECMAScript data model of SCXML.

    A document with \c{datamodel="ecmascript"} keeps its data in this model: each \c{<data>} is a variable of
    the JavaScript engine of Nt Qml (QJSEngine), and conditions, values and scripts are JavaScript.
    The system variables \c _event, \c _sessionid, \c _name and \c _ioprocessors are set, and \c In() tells
    whether a state is active.

    \code
    <scxml xmlns="http://www.w3.org/2005/07/scxml" version="1.0" datamodel="ecmascript">
        <datamodel><data id="count" expr="0"/></datamodel>
        <state id="counting">
            <transition event="tick" cond="count &lt; 2"><assign location="count" expr="count + 1"/></transition>
            <transition event="tick" target="done"/>
        </state>
        <final id="done"/>
    </scxml>
    \endcode

    \differences
    The engine is Nt's own JavaScript interpreter. The system variables can be assigned to; the
    recommendation makes that an error.
    \enddifferences

    \sa QScxmlNullDataModel
*/

/*!
    Constructs an ECMAScript data model with the given \a parent.
*/
QScxmlEcmaScriptDataModel::QScxmlEcmaScriptDataModel(QObject *parent) : QScxmlDataModel(parent) {}

/*!
    Destroys the data model.
*/
QScxmlEcmaScriptDataModel::~QScxmlEcmaScriptDataModel() = default;

/*!
    \reimp

    Creates the engine and its system variables. \a initialDataValues replace the values of the \c{<data>}
    elements of the same names.
*/
bool QScxmlEcmaScriptDataModel::setup(const QVariantMap &initialDataValues) {
    delete m_engine;
    m_engine = new QJSEngine(this);
    if (!m_helper)
        m_helper = new QScxmlEcmaScriptHelper(this);
    m_initialValues = initialDataValues;
    QJSValue global = m_engine->globalObject();
    global.setProperty(QStringLiteral("__ntScxml"), m_engine->newQObject(m_helper));
    m_engine->evaluate(QStringLiteral("function In(id) { return __ntScxml.inState(String(id)); }"));
    QScxmlStateMachine *machine = stateMachine();
    const QString session = machine ? machine->sessionId() : QString();
    global.setProperty(QStringLiteral("_sessionid"), QJSValue(session));
    global.setProperty(QStringLiteral("_name"), QJSValue(machine ? machine->name() : QString()));
    QJSValue processor = m_engine->newObject();
    processor.setProperty(QStringLiteral("location"), QJSValue(QStringLiteral("#_scxml_") + session));
    QJSValue processors = m_engine->newObject();
    processors.setProperty(QStringLiteral("http://www.w3.org/TR/scxml/#SCXMLEventProcessor"), processor);
    processors.setProperty(QStringLiteral("scxml"), processor);
    global.setProperty(QStringLiteral("_ioprocessors"), processors);
    return true;
}

static QJSValue run(QJSEngine *engine, const QString &program, bool *ok, QString *error) {
    if (!engine) {
        *ok = false;
        return QJSValue();
    }
    QJSValue result = engine->evaluate(program);
    if (result.isError()) {
        *ok = false;
        *error = result.toString();
        return QJSValue();
    }
    *ok = true;
    return result;
}

/*!
    \reimp
*/
QString QScxmlEcmaScriptDataModel::evaluateToString(const QString &expr, bool *ok) {
    return run(m_engine, QLatin1Char('(') + expr + QLatin1Char(')'), ok, &m_lastError).toString();
}

/*!
    \reimp
*/
bool QScxmlEcmaScriptDataModel::evaluateToBool(const QString &expr, bool *ok) {
    return run(m_engine, QLatin1Char('(') + expr + QLatin1Char(')'), ok, &m_lastError).toBool();
}

/*!
    \reimp
*/
QVariant QScxmlEcmaScriptDataModel::evaluateToVariant(const QString &expr, bool *ok) {
    return run(m_engine, QLatin1Char('(') + expr + QLatin1Char(')'), ok, &m_lastError).toVariant();
}

/*!
    \reimp
*/
void QScxmlEcmaScriptDataModel::evaluateToVoid(const QString &script, bool *ok) {
    run(m_engine, script, ok, &m_lastError);
}

/*!
    \reimp

    \a location must be a declared variable, or a property of one; otherwise \a ok is set to \c false and
    \a expr is not evaluated.
*/
void QScxmlEcmaScriptDataModel::evaluateAssignment(const QString &location, const QString &expr, bool *ok) {
    if (!m_engine || location.trimmed().isEmpty()) {
        *ok = false;
        return;
    }
    static const QRegularExpression separator(QStringLiteral("[.\\[]"));
    const QString trimmed = location.trimmed();
    const QRegularExpressionMatch firstSeparator = separator.match(trimmed);
    const QString base = (firstSeparator.hasMatch() ? trimmed.left(firstSeparator.capturedStart()) : trimmed).trimmed();
    if (!isIdentifier(base) || !m_engine->globalObject().hasProperty(base)) {
        *ok = false;
        m_lastError = QStringLiteral("%1 is not a declared location").arg(location);
        return;
    }
    run(m_engine, location + QStringLiteral(" = (") + expr + QStringLiteral(");"), ok, &m_lastError);
}

/*!
    \reimp
*/
void QScxmlEcmaScriptDataModel::evaluateInitialization(const QString &id, const QString &expr, bool *ok) {
    *ok = true;
    if (!m_engine) {
        *ok = false;
        return;
    }
    QJSValue global = m_engine->globalObject();
    auto it = m_initialValues.constFind(id);
    if (it != m_initialValues.cend()) {
        global.setProperty(id, toScript(m_engine, it.value()));
        return;
    }
    if (expr.trimmed().isEmpty()) {
        global.setProperty(id, QJSValue(QJSValue::UndefinedValue));
        return;
    }
    const QJSValue value = run(m_engine, QLatin1Char('(') + expr + QLatin1Char(')'), ok, &m_lastError);
    global.setProperty(id, *ok ? value : QJSValue(QJSValue::UndefinedValue));
}

/*!
    \reimp

    The loop runs over a copy of the collection, so the body may change it.
*/
void QScxmlEcmaScriptDataModel::evaluateForeach(const QString &array, const QString &item, const QString &index,
                                                bool *ok, ForeachLoopBody *body) {
    const QJSValue collection = run(m_engine, QLatin1Char('(') + array + QLatin1Char(')'), ok, &m_lastError);
    if (!*ok)
        return;
    if (!collection.isObject() || !isIdentifier(item) || (!index.isEmpty() && !isIdentifier(index))) {
        *ok = false;
        return;
    }
    QList<QJSValue> values;
    const quint32 length = collection.property(QStringLiteral("length")).toUInt();
    for (quint32 i = 0; i < length; ++i)
        values.append(collection.property(i));
    QJSValue global = m_engine->globalObject();
    for (qsizetype i = 0; i < values.size(); ++i) {
        global.setProperty(item, values.at(i));
        if (!index.isEmpty())
            global.setProperty(index, QJSValue(static_cast<double>(i)));
        body->run(ok);
        if (!*ok)
            return;
    }
}

/*!
    \reimp
*/
void QScxmlEcmaScriptDataModel::setScxmlEvent(const QScxmlEvent &event) {
    if (!m_engine)
        return;
    QJSValue e = m_engine->newObject();
    e.setProperty(QStringLiteral("name"), QJSValue(event.name()));
    e.setProperty(QStringLiteral("type"), QJSValue(event.scxmlType()));
    e.setProperty(QStringLiteral("sendid"),
                  event.sendId().isEmpty() ? QJSValue(QJSValue::UndefinedValue) : QJSValue(event.sendId()));
    e.setProperty(QStringLiteral("origin"),
                  event.origin().isEmpty() ? QJSValue(QJSValue::UndefinedValue) : QJSValue(event.origin()));
    e.setProperty(QStringLiteral("origintype"),
                  event.originType().isEmpty() ? QJSValue(QJSValue::UndefinedValue) : QJSValue(event.originType()));
    e.setProperty(QStringLiteral("invokeid"),
                  event.invokeId().isEmpty() ? QJSValue(QJSValue::UndefinedValue) : QJSValue(event.invokeId()));
    e.setProperty(QStringLiteral("data"), toScript(m_engine, event.data()));
    m_engine->globalObject().setProperty(QStringLiteral("_event"), e);
}

/*!
    \reimp
*/
QVariant QScxmlEcmaScriptDataModel::scxmlProperty(const QString &name) const {
    return m_engine ? m_engine->globalObject().property(name).toVariant() : QVariant();
}

/*!
    \reimp
*/
bool QScxmlEcmaScriptDataModel::hasScxmlProperty(const QString &name) const {
    return m_engine && m_engine->globalObject().hasProperty(name);
}

/*!
    \reimp

    Sets the variable \a name to \a value; \a context is not used.
*/
bool QScxmlEcmaScriptDataModel::setScxmlProperty(const QString &name, const QVariant &value, const QString &context) {
    (void)context;
    if (!m_engine || !isIdentifier(name))
        return false;
    m_engine->globalObject().setProperty(name, toScript(m_engine, value));
    return true;
}

#include "moc_qscxmlecmascriptdatamodel.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
#include "moc_qscxmlecmascripthelper_p.cpp"  // NOLINT(bugprone-suspicious-include): generated by ntmoc
