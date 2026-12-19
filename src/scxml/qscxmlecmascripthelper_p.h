// MIT License - see LICENSE
#pragma once

// The object that the ECMAScript data model gives its scripts, for In().

#include <QObject>
#include <QPointer>
#include <QScxmlDataModel>
#include <QScxmlStateMachine>

class QScxmlEcmaScriptHelper : public QObject {
    Q_OBJECT
public:
    explicit QScxmlEcmaScriptHelper(QScxmlDataModel *model) : QObject(model), m_model(model) {}

    Q_INVOKABLE bool inState(const QString &id) const {
        QScxmlStateMachine *machine = m_model ? m_model->stateMachine() : nullptr;
        return machine && machine->isActive(id);
    }

private:
    QPointer<QScxmlDataModel> m_model;
};
