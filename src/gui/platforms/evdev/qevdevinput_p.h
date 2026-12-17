// MIT License - see LICENSE
#pragma once

// The input devices of the platforms that own a whole screen (linuxfb and eglfs), read from the kernel's evdev
// devices (/dev/input/event*) as Qt's evdev plugins read them: keyboards, mice (relative, and absolute ones such as
// the pointer of a virtual machine) and touch screens (multi-touch protocols A and B, and single touch).
//
// As in Qt, the devices are found by themselves, and new ones are picked up when they are plugged in, unless
// QT_QPA_EVDEV_KEYBOARD_PARAMETERS, QT_QPA_EVDEV_MOUSE_PARAMETERS or QT_QPA_EVDEV_TOUCHSCREEN_PARAMETERS names the
// devices of its kind. Each variable is a list of options separated by colons; an option that starts with / is a
// device. The options:
//
// - grab=1: the device's events go to this application only (EVIOCGRAB).
// - rotate=90, 180 or 270 (touch screens): the screen is turned by that many degrees clockwise.
// - invertx, inverty (touch screens): the axis runs the other way.
// - abs (mice): the device reports positions, not moves.
//
// A named device that is not an evdev device (a pipe in a test) is taken for a device of the kind that named it.

#include <QtCore/qlist.h>
#include <QtCore/qpoint.h>
#include <QtCore/qstring.h>

#include <memory>
#include <vector>

class QFbIntegration;
class QFileSystemWatcher;
class QSocketNotifier;
struct input_event;

namespace QtEvdevPrivate {

class KeyboardState;

// What the options of one QT_QPA_EVDEV_*_PARAMETERS variable say.
struct DeviceOptions {
    QList<QString> devices; // the devices named; empty to find them
    bool grab = false;
    int rotate = 0; // 0, 90, 180 or 270
    bool invertX = false;
    bool invertY = false;
    bool absolute = false;
};

// Reads the options of one variable, such as "/dev/input/event2:rotate=90:invertx".
DeviceOptions parseDeviceOptions(const QString &spec);

// Where a touch at (x, y) in the device's range [0, 1] lands, in the same range, once the options turned and
// mirrored it.
QPointF transformTouch(const QPointF &normalized, const DeviceOptions &options);

class InputManager {
public:
    explicit InputManager(QFbIntegration *integration);
    ~InputManager();
    InputManager(const InputManager &) = delete;
    InputManager &operator=(const InputManager &) = delete;

    // The number of devices of each kind that are open.
    int keyboardCount() const;
    int mouseCount() const;
    int touchCount() const;

private:
    struct Device;
    enum Kind { Keyboard = 1, Mouse = 2, Touch = 4 };

    void scan();
    bool isOpen(const QString &path) const;
    void open(const QString &path, int kinds, bool named);
    void close(Device *device);
    void read(Device *device);
    void handle(Device *device, const input_event &event);
    void report(Device *device);
    void reportTouch(Device *device);
    void updateMousePresence();
    int count(int kind) const;

    QFbIntegration *m_integration;
    std::unique_ptr<KeyboardState> m_keyboard;
    DeviceOptions m_keyboardOptions;
    DeviceOptions m_mouseOptions;
    DeviceOptions m_touchOptions;
    std::vector<std::unique_ptr<Device>> m_devices;
    std::unique_ptr<QFileSystemWatcher> m_watcher;
    Qt::MouseButtons m_buttons;
};

} // namespace QtEvdevPrivate
