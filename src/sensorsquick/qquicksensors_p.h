// MIT License - see LICENSE
#pragma once

#include <QtCore/qobject.h>
#include <QtCore/qstringlist.h>

// The QmlSensors singleton: the sensor types and backends there are.
class QQuickSensors : public QObject {
    Q_OBJECT
public:
    explicit QQuickSensors(QObject *parent = nullptr) : QObject(parent) {}

    Q_INVOKABLE QStringList sensorTypes() const;
    Q_INVOKABLE QStringList sensorsForType(const QString &type) const;
    Q_INVOKABLE QString defaultSensorForType(const QString &type) const;
};
