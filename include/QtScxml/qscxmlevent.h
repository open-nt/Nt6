// MIT License - see LICENSE
#pragma once

#include <QtCore/qmetatype.h>
#include <QtCore/qstring.h>
#include <QtCore/qvariant.h>

class QScxmlEvent {
    Q_GADGET
    Q_PROPERTY(QString name READ name WRITE setName)
    Q_PROPERTY(EventType eventType READ eventType WRITE setEventType)
    Q_PROPERTY(QString scxmlType READ scxmlType)
    Q_PROPERTY(QString sendId READ sendId WRITE setSendId)
    Q_PROPERTY(QString origin READ origin WRITE setOrigin)
    Q_PROPERTY(QString originType READ originType WRITE setOriginType)
    Q_PROPERTY(QString invokeId READ invokeId WRITE setInvokeId)
    Q_PROPERTY(int delay READ delay WRITE setDelay)
    Q_PROPERTY(QVariant data READ data WRITE setData)
    Q_PROPERTY(bool errorEvent READ isErrorEvent)
    Q_PROPERTY(QString errorMessage READ errorMessage WRITE setErrorMessage)
public:
    enum EventType { PlatformEvent, InternalEvent, ExternalEvent };
    Q_ENUM(EventType)

    QScxmlEvent();
    QScxmlEvent(const QScxmlEvent &other);
    QScxmlEvent &operator=(const QScxmlEvent &other);
    ~QScxmlEvent();

    QString name() const;
    void setName(const QString &name);
    EventType eventType() const;
    void setEventType(const EventType &type);
    QString scxmlType() const;
    QString sendId() const;
    void setSendId(const QString &sendId);
    QString origin() const;
    void setOrigin(const QString &origin);
    QString originType() const;
    void setOriginType(const QString &originType);
    QString invokeId() const;
    void setInvokeId(const QString &invokeId);
    int delay() const;
    void setDelay(int delayInMiliSecs);
    QVariant data() const;
    void setData(const QVariant &data);
    bool isErrorEvent() const;
    QString errorMessage() const;
    void setErrorMessage(const QString &message);

    Q_INVOKABLE void clear();

private:
    QString m_name;
    EventType m_eventType = ExternalEvent;
    QString m_sendId;
    QString m_origin;
    QString m_originType;
    QString m_invokeId;
    int m_delay = 0;
    QVariant m_data;
    QString m_errorMessage;
};

Q_DECLARE_METATYPE(QScxmlEvent)
