// MIT License - see LICENSE
#pragma once

#include <QtGui/qinputdevice.h>

// The list of the input devices that QInputDevice::devices() reports. A platform plugin registers the devices it
// knows; QPointingDevice::primaryPointingDevice() and QInputDevice::primaryKeyboard() register a default one when the
// list has none of their kind.
struct QInputDevicePrivate {
    static void registerDevice(const QInputDevice *device);
    static void unregisterDevice(const QInputDevice *device);
    static bool isRegistered(const QInputDevice *device);
    static const QInputDevice *firstOf(QInputDevice::DeviceTypes types, const QString &seatName);
};
