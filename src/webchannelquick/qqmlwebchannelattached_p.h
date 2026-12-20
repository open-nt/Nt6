// MIT License - see LICENSE
#pragma once

#include <QtCore/qobject.h>
#include <QtCore/qstring.h>

// The attached properties of WebChannel: WebChannel.id, the identifier an object is published under.
class QQmlWebChannelAttached : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString id READ id WRITE setId NOTIFY idChanged)
public:
    explicit QQmlWebChannelAttached(QObject *parent) : QObject(parent) {}

    QString id() const { return m_id; }
    void setId(const QString &id) {
        if (m_id == id)
            return;
        m_id = id;
        emit idChanged(id);
    }

signals:
    void idChanged(const QString &id) { emitSignal(&QQmlWebChannelAttached::idChanged, id); }

private:
    QString m_id;
};
