// MIT License - see LICENSE
#pragma once

#include <QtCore/qlist.h>
#include <QtCore/qobject.h>
#include <QtCore/qstring.h>

class QFeedbackActuator : public QObject {
    Q_OBJECT
    Q_PROPERTY(int id READ id CONSTANT)
    Q_PROPERTY(QString name READ name CONSTANT)
    Q_PROPERTY(QFeedbackActuator::State state READ state CONSTANT)
    Q_PROPERTY(bool valid READ isValid CONSTANT)
    Q_PROPERTY(bool enabled READ isEnabled WRITE setEnabled NOTIFY enabledChanged)
public:
    enum Capability { Envelope, Period };
    Q_ENUM(Capability)

    enum State { Busy, Ready, Unknown };
    Q_ENUM(State)

    explicit QFeedbackActuator(QObject *parent = nullptr);
    ~QFeedbackActuator() override;

    int id() const;
    bool isValid() const;
    QString name() const;
    State state() const;

    Q_INVOKABLE bool isCapabilitySupported(Capability capability) const;

    bool isEnabled() const;
    void setEnabled(bool enabled);

    static QList<QFeedbackActuator *> actuators();

    bool operator==(const QFeedbackActuator &other) const;

Q_SIGNALS:
    void enabledChanged();

private:
    QFeedbackActuator(QObject *parent, int id);
    int m_id = -1;
};
