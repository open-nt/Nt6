// MIT License - see LICENSE
#pragma once

#include <QtCore/qobject.h>
#include <QtDBus/qdbusmessage.h>

#include <functional>

// Receives D-Bus signals for the BlueZ backend, whose classes are not QObjects: QDBusConnection::connect()
// names its slot with SLOT().
class QBluetoothDBusRelay : public QObject {
    Q_OBJECT

public:
    explicit QBluetoothDBusRelay(std::function<void(const QDBusMessage &)> handler, QObject *parent = nullptr)
        : QObject(parent), m_handler(std::move(handler)) {}

public slots:
    void relay(const QDBusMessage &message) {
        if (m_handler)
            m_handler(message);
    }

private:
    std::function<void(const QDBusMessage &)> m_handler;
};
