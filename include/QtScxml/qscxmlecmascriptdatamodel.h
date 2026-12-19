// MIT License - see LICENSE
#pragma once

#include <QtScxml/qscxmldatamodel.h>

class QJSEngine;
class QScxmlEcmaScriptHelper;

class QScxmlEcmaScriptDataModel : public QScxmlDataModel {
    Q_OBJECT
public:
    explicit QScxmlEcmaScriptDataModel(QObject *parent = nullptr);
    ~QScxmlEcmaScriptDataModel() override;

    Q_INVOKABLE bool setup(const QVariantMap &initialDataValues) override;
    QString evaluateToString(const QString &expr, bool *ok) override;
    bool evaluateToBool(const QString &expr, bool *ok) override;
    QVariant evaluateToVariant(const QString &expr, bool *ok) override;
    void evaluateToVoid(const QString &script, bool *ok) override;
    void evaluateAssignment(const QString &location, const QString &expr, bool *ok) override;
    void evaluateInitialization(const QString &id, const QString &expr, bool *ok) override;
    void evaluateForeach(const QString &array, const QString &item, const QString &index, bool *ok,
                         ForeachLoopBody *body) override;
    void setScxmlEvent(const QScxmlEvent &event) override;
    QVariant scxmlProperty(const QString &name) const override;
    bool hasScxmlProperty(const QString &name) const override;
    bool setScxmlProperty(const QString &name, const QVariant &value, const QString &context) override;

private:
    QJSEngine *m_engine = nullptr;
    QScxmlEcmaScriptHelper *m_helper = nullptr;
    QVariantMap m_initialValues;
    QString m_lastError;
};
