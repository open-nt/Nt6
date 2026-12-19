// MIT License - see LICENSE
#pragma once

#include <QtCore/qobject.h>
#include <QtCore/qvariant.h>
#include <QtScxml/qscxmlevent.h>

class QScxmlStateMachine;

class QScxmlDataModel : public QObject {
    Q_OBJECT
    Q_PROPERTY(QScxmlStateMachine *stateMachine READ stateMachine WRITE setStateMachine NOTIFY stateMachineChanged)
public:
    class ForeachLoopBody {
    public:
        virtual ~ForeachLoopBody();
        /*!
            Runs the body of the loop once, and sets \a ok to \c false if the loop should stop with an error.
        */
        virtual void run(bool *ok) = 0;
    };

    explicit QScxmlDataModel(QObject *parent = nullptr);
    ~QScxmlDataModel() override;

    void setStateMachine(QScxmlStateMachine *stateMachine);
    QScxmlStateMachine *stateMachine() const;

    Q_INVOKABLE virtual bool setup(const QVariantMap &initialDataValues) = 0;

    /*!
        Evaluates the expression \a expr and returns its value as a string. Sets \a ok to \c false on an error.
    */
    virtual QString evaluateToString(const QString &expr, bool *ok) = 0;
    /*!
        Evaluates the condition \a expr and returns its value. Sets \a ok to \c false on an error.
    */
    virtual bool evaluateToBool(const QString &expr, bool *ok) = 0;
    /*!
        Evaluates the expression \a expr and returns its value. Sets \a ok to \c false on an error.
    */
    virtual QVariant evaluateToVariant(const QString &expr, bool *ok) = 0;
    /*!
        Runs the script \a script, the text of a \c{<script>} element. Sets \a ok to \c false on an error.
    */
    virtual void evaluateToVoid(const QString &script, bool *ok) = 0;
    /*!
        Assigns the value of \a expr to \a location, as \c{<assign>} does. Sets \a ok to \c false on an error.
    */
    virtual void evaluateAssignment(const QString &location, const QString &expr, bool *ok) = 0;
    /*!
        Initializes the data item \a id with the value of \a expr, as \c{<data>} does, unless the initial values
        given to setup() have one for it. Sets \a ok to \c false on an error.
    */
    virtual void evaluateInitialization(const QString &id, const QString &expr, bool *ok) = 0;
    /*!
        Runs \a body once for each item of the collection that \a array evaluates to, with the item in the
        variable \a item and its position in the variable \a index (if not empty), as \c{<foreach>} does. Sets
        \a ok to \c false on an error.
    */
    virtual void evaluateForeach(const QString &array, const QString &item, const QString &index, bool *ok,
                                 ForeachLoopBody *body) = 0;

    /*!
        Makes \a event the current event, the one that \c _event refers to.
    */
    virtual void setScxmlEvent(const QScxmlEvent &event) = 0;

    /*!
        Returns the value of the data item \a name.
    */
    virtual QVariant scxmlProperty(const QString &name) const = 0;
    /*!
        Returns \c true if there is a data item \a name.
    */
    virtual bool hasScxmlProperty(const QString &name) const = 0;
    /*!
        Sets the data item \a name to \a value and returns \c true if it could; \a context says where the
        request came from, for error messages.
    */
    virtual bool setScxmlProperty(const QString &name, const QVariant &value, const QString &context) = 0;

signals:
    /*!
        This signal is emitted when the data model is given to another state machine, \a stateMachine.

        \sa setStateMachine()
    */
    void stateMachineChanged(QScxmlStateMachine *stateMachine) {
        emitSignal(&QScxmlDataModel::stateMachineChanged, stateMachine);
    }

private:
    QScxmlStateMachine *m_stateMachine = nullptr;
};
