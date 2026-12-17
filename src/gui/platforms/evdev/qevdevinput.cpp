// MIT License - see LICENSE
#include "qevdevinput_p.h"

#include "platforms/evdev/qevdevkeymap_p.h"
#include "platforms/fb/qfbintegration_p.h"

#include <QtCore/qdir.h>
#include <QtCore/qfilesystemwatcher.h>
#include <QtCore/qsocketnotifier.h>

#include <algorithm>
#include <array>
#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <map>

#include <fcntl.h>
#include <linux/input.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <unistd.h>

namespace QtEvdevPrivate {

namespace {

constexpr int bitsPerLong = static_cast<int>(sizeof(unsigned long) * 8);

template <std::size_t N> bool testBit(const std::array<unsigned long, N> &bits, int bit) {
    return (bits[static_cast<std::size_t>(bit / bitsPerLong)] >> (bit % bitsPerLong)) & 1UL;
}

constexpr std::size_t longsFor(int bits) { return static_cast<std::size_t>((bits + bitsPerLong - 1) / bitsPerLong); }

Qt::MouseButton buttonFor(std::uint16_t code) {
    switch (code) {
    case BTN_LEFT:
        return Qt::LeftButton;
    case BTN_RIGHT:
        return Qt::RightButton;
    case BTN_MIDDLE:
        return Qt::MiddleButton;
    case BTN_SIDE:
        return Qt::BackButton;
    case BTN_EXTRA:
        return Qt::ForwardButton;
    case BTN_BACK:
        return Qt::BackButton;
    case BTN_FORWARD:
        return Qt::ForwardButton;
    default:
        return Qt::NoButton;
    }
}

// An axis and the range that the device reports on it.
struct Axis {
    int minimum = 0;
    int maximum = -1; // unknown while below minimum

    bool known() const { return maximum > minimum; }
    qreal normalize(int value) const { return known() ? qreal(value - minimum) / qreal(maximum - minimum + 1) : 0.0; }
};

Axis readAxis(int fd, unsigned int code) {
    Axis axis;
    input_absinfo info{};
    if (ioctl(fd, EVIOCGABS(code), &info) == 0) {
        axis.minimum = info.minimum;
        axis.maximum = info.maximum;
    }
    return axis;
}

} // namespace

DeviceOptions parseDeviceOptions(const QString &spec) {
    DeviceOptions options;
    for (const QString &item : spec.split(QChar(':'), Qt::SkipEmptyParts)) {
        if (item.startsWith(QChar('/'))) {
            options.devices.append(item);
            continue;
        }
        const qsizetype equals = item.indexOf(QChar('='));
        const QString name = equals < 0 ? item : item.left(equals);
        const QString value = equals < 0 ? QString() : item.mid(equals + 1);
        if (name == QLatin1String("grab")) {
            options.grab = value.isEmpty() || value.toInt() != 0;
        } else if (name == QLatin1String("rotate")) {
            const int degrees = value.toInt();
            if (degrees == 90 || degrees == 180 || degrees == 270)
                options.rotate = degrees;
        } else if (name == QLatin1String("invertx")) {
            options.invertX = true;
        } else if (name == QLatin1String("inverty")) {
            options.invertY = true;
        } else if (name == QLatin1String("abs")) {
            options.absolute = true;
        }
    }
    return options;
}

QPointF transformTouch(const QPointF &normalized, const DeviceOptions &options) {
    qreal x = options.invertX ? 1.0 - normalized.x() : normalized.x();
    qreal y = options.invertY ? 1.0 - normalized.y() : normalized.y();
    switch (options.rotate) {
    case 90:
        return QPointF(1.0 - y, x);
    case 180:
        return QPointF(1.0 - x, 1.0 - y);
    case 270:
        return QPointF(y, 1.0 - x);
    default:
        return QPointF(x, y);
    }
}

// One finger as a touch device follows it between reports.
struct Contact {
    int trackingId = -1; // -1 when the slot is empty
    int x = 0;
    int y = 0;
    int pressure = 0;
    bool changed = false;
};

struct InputManager::Device {
    QString path;
    int fd = -1;
    int kinds = 0;
    bool named = false;   // named by a variable, so it is not found again when it goes away
    bool pipe = false;    // not an evdev device: a pipe that a test writes
    bool dropped = false; // events were lost (SYN_DROPPED) until the next report
    std::unique_ptr<QSocketNotifier> notifier;
    std::array<char, sizeof(input_event) * 64> buffer{};
    std::size_t buffered = 0;

    // Mouse
    bool absoluteMouse = false;
    int dx = 0, dy = 0;
    int wheelX = 0, wheelY = 0; // in eighths of a degree times 120 / 15, that is 120 a notch
    bool hiResWheel = false, hiResHWheel = false;
    bool moved = false;
    int absX = 0, absY = 0;
    Axis mouseX, mouseY;

    // Touch
    Axis touchX, touchY, pressureAxis;
    std::map<int, Contact> contactSlots; // by slot, protocol B (and the single contact of single-touch devices, slot 0)
    int currentSlot = 0;
    bool multiTouch = false;
    bool protocolA = false;
    std::vector<Contact> protocolAContacts; // the contacts of the report being read, protocol A
    Contact pending;                        // the contact being read, protocol A
    std::map<int, QPointF> reported;        // the fingers down in the last report, by id, on the screen
    bool touchDown = false;                 // BTN_TOUCH, single touch
};

InputManager::InputManager(QFbIntegration *integration)
    : m_integration(integration), m_keyboard(std::make_unique<KeyboardState>()) {
    m_keyboardOptions = parseDeviceOptions(QString::fromLocal8Bit(qgetenv("QT_QPA_EVDEV_KEYBOARD_PARAMETERS")));
    m_mouseOptions = parseDeviceOptions(QString::fromLocal8Bit(qgetenv("QT_QPA_EVDEV_MOUSE_PARAMETERS")));
    m_touchOptions = parseDeviceOptions(QString::fromLocal8Bit(qgetenv("QT_QPA_EVDEV_TOUCHSCREEN_PARAMETERS")));
    for (const QString &path : m_keyboardOptions.devices)
        open(path, Keyboard, true);
    for (const QString &path : m_mouseOptions.devices)
        open(path, Mouse, true);
    for (const QString &path : m_touchOptions.devices)
        open(path, Touch, true);
    if (m_keyboardOptions.devices.isEmpty() || m_mouseOptions.devices.isEmpty() || m_touchOptions.devices.isEmpty()) {
        scan();
        if (QDir(QStringLiteral("/dev/input")).exists()) {
            m_watcher = std::make_unique<QFileSystemWatcher>();
            m_watcher->addPath(QStringLiteral("/dev/input"));
            QObject::connect(m_watcher.get(), &QFileSystemWatcher::directoryChanged, [this] { scan(); });
        }
    }
    updateMousePresence();
}

InputManager::~InputManager() {
    m_watcher.reset();
    while (!m_devices.empty())
        close(m_devices.back().get());
}

int InputManager::count(int kind) const {
    return static_cast<int>(
        std::count_if(m_devices.begin(), m_devices.end(), [kind](const auto &d) { return (d->kinds & kind) != 0; }));
}

int InputManager::keyboardCount() const { return count(Keyboard); }
int InputManager::mouseCount() const { return count(Mouse); }
int InputManager::touchCount() const { return count(Touch); }

bool InputManager::isOpen(const QString &path) const {
    return std::any_of(m_devices.begin(), m_devices.end(), [&path](const auto &d) { return d->path == path; });
}

// Opens the event devices that are not open yet, for the kinds that no variable names devices for.
void InputManager::scan() {
    int wanted = 0;
    if (m_keyboardOptions.devices.isEmpty())
        wanted |= Keyboard;
    if (m_mouseOptions.devices.isEmpty())
        wanted |= Mouse;
    if (m_touchOptions.devices.isEmpty())
        wanted |= Touch;
    const QDir dir(QStringLiteral("/dev/input"));
    for (const QString &name : dir.entryList(QDir::System | QDir::Files)) {
        if (!name.startsWith(QLatin1String("event")))
            continue;
        const QString path = dir.absoluteFilePath(name);
        if (!isOpen(path))
            open(path, wanted, false);
    }
    updateMousePresence();
}

void InputManager::open(const QString &path, int kinds, bool named) {
    if (kinds == 0)
        return;
    const QByteArray native = path.toLocal8Bit();
    const int fd = ::open(native.constData(), O_RDONLY | O_NONBLOCK | O_CLOEXEC);
    if (fd < 0) {
        if (named)
            qWarning("evdev: cannot open %s: %s", native.constData(), std::strerror(errno));
        return;
    }
    auto device = std::make_unique<Device>();
    device->path = path;
    device->fd = fd;
    device->named = named;

    std::array<unsigned long, longsFor(EV_CNT)> types{};
    std::array<unsigned long, longsFor(KEY_CNT)> keys{};
    std::array<unsigned long, longsFor(REL_CNT)> rels{};
    std::array<unsigned long, longsFor(ABS_CNT)> abss{};
    std::array<unsigned long, longsFor(INPUT_PROP_CNT)> props{};
    if (ioctl(fd, EVIOCGBIT(0, sizeof(types)), types.data()) < 0) {
        // Not an evdev device: only one that a variable names, taken for a device of its kind.
        struct stat info = {};
        if (!named || fstat(fd, &info) != 0 || S_ISCHR(info.st_mode)) {
            ::close(fd);
            return;
        }
        device->pipe = true;
        device->kinds = kinds;
        device->absoluteMouse = m_mouseOptions.absolute;
        device->multiTouch = true;
    } else {
        ioctl(fd, EVIOCGBIT(EV_KEY, sizeof(keys)), keys.data());
        ioctl(fd, EVIOCGBIT(EV_REL, sizeof(rels)), rels.data());
        ioctl(fd, EVIOCGBIT(EV_ABS, sizeof(abss)), abss.data());
        ioctl(fd, EVIOCGPROP(sizeof(props)), props.data());
        const bool hasKeys = testBit(types, EV_KEY);
        const bool hasRel = testBit(types, EV_REL) && testBit(rels, REL_X) && testBit(rels, REL_Y);
        const bool hasAbs = testBit(types, EV_ABS) && testBit(abss, ABS_X) && testBit(abss, ABS_Y);
        const bool hasMt =
            testBit(types, EV_ABS) && testBit(abss, ABS_MT_POSITION_X) && testBit(abss, ABS_MT_POSITION_Y);
        const bool leftButton = hasKeys && testBit(keys, BTN_LEFT);
        const bool touchButton = hasKeys && testBit(keys, BTN_TOUCH);
        const bool direct = testBit(props, INPUT_PROP_DIRECT);
        const bool touchpad = hasKeys && testBit(keys, BTN_TOOL_FINGER) && !direct;
        int found = 0;
        // A keyboard has letters, not only a few buttons (power buttons and remote controls report keys too).
        if (hasKeys && testBit(keys, KEY_A) && testBit(keys, KEY_Z) && testBit(keys, KEY_SPACE))
            found |= Keyboard;
        if ((hasMt || hasAbs) && (direct || (touchButton && !leftButton && !touchpad)))
            found |= Touch;
        else if (leftButton && (hasRel || hasAbs))
            found |= Mouse;
        device->kinds = found & kinds;
        if (named && device->kinds == 0)
            device->kinds = kinds; // named for this kind: trusted, as in Qt
        if (device->kinds == 0) {
            ::close(fd);
            return;
        }
        device->absoluteMouse = !hasRel && hasAbs;
        device->multiTouch = hasMt;
        device->hiResWheel = testBit(rels, REL_WHEEL_HI_RES);
        device->hiResHWheel = testBit(rels, REL_HWHEEL_HI_RES);
        device->mouseX = readAxis(fd, ABS_X);
        device->mouseY = readAxis(fd, ABS_Y);
        device->touchX = readAxis(fd, hasMt ? ABS_MT_POSITION_X : ABS_X);
        device->touchY = readAxis(fd, hasMt ? ABS_MT_POSITION_Y : ABS_Y);
        device->pressureAxis = readAxis(fd, hasMt ? ABS_MT_PRESSURE : ABS_PRESSURE);
        device->protocolA = hasMt && !testBit(abss, ABS_MT_SLOT);
        if (hasMt && !device->protocolA) {
            input_absinfo slot{};
            if (ioctl(fd, EVIOCGABS(ABS_MT_SLOT), &slot) == 0)
                device->currentSlot = slot.value;
        }
        const bool grab = ((device->kinds & Keyboard) && m_keyboardOptions.grab) ||
                          ((device->kinds & Mouse) && m_mouseOptions.grab) ||
                          ((device->kinds & Touch) && m_touchOptions.grab);
        if (grab && ioctl(fd, EVIOCGRAB, 1) != 0)
            qWarning("evdev: cannot grab %s: %s", native.constData(), std::strerror(errno));
    }
    // Without a range (a pipe), a touch or an absolute pointer reports screen coordinates.
    const QRect screen = m_integration->screen()->geometry();
    for (Axis *axis : {&device->mouseX, &device->touchX})
        if (!axis->known())
            *axis = Axis{0, screen.width() - 1};
    for (Axis *axis : {&device->mouseY, &device->touchY})
        if (!axis->known())
            *axis = Axis{0, screen.height() - 1};
    const QPointF cursor = m_integration->cursorPos();
    device->absX = static_cast<int>(cursor.x());
    device->absY = static_cast<int>(cursor.y());

    Device *raw = device.get();
    device->notifier = std::make_unique<QSocketNotifier>(static_cast<qintptr>(fd), QSocketNotifier::Read);
    QObject::connect(device->notifier.get(), &QSocketNotifier::activated, [this, raw] { read(raw); });
    m_devices.push_back(std::move(device));
}

void InputManager::close(Device *device) {
    if (device->kinds & Touch && !device->reported.empty())
        m_integration->touchCancel();
    device->notifier.reset();
    if (device->fd >= 0)
        ::close(device->fd);
    m_devices.erase(
        std::remove_if(m_devices.begin(), m_devices.end(), [device](const auto &d) { return d.get() == device; }),
        m_devices.end());
}

void InputManager::updateMousePresence() { m_integration->setMousePresent(mouseCount() > 0); }

void InputManager::read(Device *device) {
    for (;;) {
        const ssize_t n =
            ::read(device->fd, device->buffer.data() + device->buffered, device->buffer.size() - device->buffered);
        if (n < 0) {
            if (errno == EINTR)
                continue;
            if (errno == EAGAIN || errno == EWOULDBLOCK)
                return;
            // The device went away (ENODEV): it is found again if it comes back.
            close(device);
            updateMousePresence();
            return;
        }
        if (n == 0) {
            if (device->pipe) {
                // The writer closed the pipe: open it again, so that the next writer is read.
                const QString path = device->path;
                const int kinds = device->kinds;
                close(device);
                open(path, kinds, true);
            } else {
                close(device);
                updateMousePresence();
            }
            return;
        }
        device->buffered += static_cast<std::size_t>(n);
        const std::size_t whole = device->buffered / sizeof(input_event);
        for (std::size_t i = 0; i < whole; ++i) {
            input_event event{};
            std::memcpy(&event, device->buffer.data() + i * sizeof(input_event), sizeof(input_event));
            handle(device, event);
        }
        const std::size_t used = whole * sizeof(input_event);
        std::memmove(device->buffer.data(), device->buffer.data() + used, device->buffered - used);
        device->buffered -= used;
    }
}

void InputManager::handle(Device *device, const input_event &event) {
    if (event.type == EV_SYN) {
        if (event.code == SYN_DROPPED) {
            device->dropped = true;
        } else if (event.code == SYN_REPORT) {
            if (device->dropped) {
                device->dropped = false;
                device->dx = device->dy = device->wheelX = device->wheelY = 0;
                device->moved = false;
            } else {
                report(device);
            }
        } else if (event.code == SYN_MT_REPORT && device->protocolA) {
            device->protocolAContacts.push_back(device->pending);
            device->pending = Contact{};
        }
        return;
    }
    if (device->dropped)
        return;

    if (event.type == EV_KEY) {
        const Qt::MouseButton button = buttonFor(event.code);
        if (button != Qt::NoButton && (device->kinds & Mouse)) {
            report(device); // the moves before the press
            const bool pressed = event.value != 0;
            if (pressed)
                m_buttons |= button;
            else
                m_buttons &= ~Qt::MouseButtons(button);
            m_integration->mouseButton(m_integration->cursorPos(), m_buttons, button, pressed, m_keyboard->modifiers());
            return;
        }
        if (event.code == BTN_TOUCH && (device->kinds & Touch)) {
            device->touchDown = event.value != 0;
            if (!device->multiTouch) {
                Contact &contact = device->contactSlots[0];
                contact.trackingId = device->touchDown ? 0 : -1;
                contact.changed = true;
            }
            return;
        }
        if (device->kinds & Keyboard) {
            if (event.code >= BTN_MISC && event.code < KEY_OK)
                return; // a button, not a key
            const bool pressed = event.value != 0;
            const bool repeat = event.value == 2;
            const KeyboardState::Result r = m_keyboard->key(event.code, pressed, repeat);
            if (r.key == 0)
                return;
            m_integration->key(pressed ? QEvent::KeyPress : QEvent::KeyRelease, r.key, r.modifiers, event.code, r.text,
                               repeat);
        }
        return;
    }

    if (event.type == EV_REL && (device->kinds & Mouse)) {
        switch (event.code) {
        case REL_X:
            device->dx += event.value;
            device->moved = true;
            break;
        case REL_Y:
            device->dy += event.value;
            device->moved = true;
            break;
        case REL_WHEEL:
            if (!device->hiResWheel)
                device->wheelY += event.value * 120;
            break;
        case REL_HWHEEL:
            if (!device->hiResHWheel)
                device->wheelX -= event.value * 120;
            break;
        case REL_WHEEL_HI_RES:
            device->wheelY += event.value;
            break;
        case REL_HWHEEL_HI_RES:
            device->wheelX -= event.value;
            break;
        default:
            break;
        }
        return;
    }

    if (event.type == EV_ABS) {
        if ((device->kinds & Mouse) && !(device->kinds & Touch)) {
            if (event.code == ABS_X) {
                device->absX = event.value;
                device->moved = true;
            } else if (event.code == ABS_Y) {
                device->absY = event.value;
                device->moved = true;
            }
            device->absoluteMouse = true;
            return;
        }
        if (!(device->kinds & Touch))
            return;
        if (device->protocolA) {
            switch (event.code) {
            case ABS_MT_POSITION_X:
                device->pending.x = event.value;
                break;
            case ABS_MT_POSITION_Y:
                device->pending.y = event.value;
                break;
            case ABS_MT_PRESSURE:
                device->pending.pressure = event.value;
                break;
            case ABS_MT_TRACKING_ID:
                device->pending.trackingId = event.value;
                break;
            default:
                break;
            }
            return;
        }
        if (device->multiTouch) {
            if (event.code == ABS_MT_SLOT) {
                device->currentSlot = event.value;
                return;
            }
            Contact &contact = device->contactSlots[device->currentSlot];
            switch (event.code) {
            case ABS_MT_TRACKING_ID:
                contact.trackingId = event.value;
                break;
            case ABS_MT_POSITION_X:
                contact.x = event.value;
                break;
            case ABS_MT_POSITION_Y:
                contact.y = event.value;
                break;
            case ABS_MT_PRESSURE:
                contact.pressure = event.value;
                break;
            default:
                return;
            }
            contact.changed = true;
            return;
        }
        Contact &contact = device->contactSlots[0];
        switch (event.code) {
        case ABS_X:
            contact.x = event.value;
            break;
        case ABS_Y:
            contact.y = event.value;
            break;
        case ABS_PRESSURE:
            contact.pressure = event.value;
            break;
        default:
            return;
        }
        contact.changed = true;
    }
}

// The end of a report (SYN_REPORT), or a button that needs the moves before it: sends what changed.
void InputManager::report(Device *device) {
    if (device->kinds & Mouse) {
        const QRect screen = m_integration->screen()->geometry();
        if (device->moved) {
            QPointF pos;
            if (device->absoluteMouse) {
                pos = QPointF(screen.left() + device->mouseX.normalize(device->absX) * screen.width(),
                              screen.top() + device->mouseY.normalize(device->absY) * screen.height());
            } else {
                pos = m_integration->cursorPos() + QPointF(device->dx, device->dy);
            }
            pos.setX(std::clamp(pos.x(), qreal(screen.left()), qreal(screen.right())));
            pos.setY(std::clamp(pos.y(), qreal(screen.top()), qreal(screen.bottom())));
            device->dx = device->dy = 0;
            device->moved = false;
            if (pos != m_integration->cursorPos())
                m_integration->mouseMoved(pos, m_buttons, m_keyboard->modifiers());
        }
        if (device->wheelX || device->wheelY) {
            const QPoint angle(device->wheelX, device->wheelY);
            device->wheelX = device->wheelY = 0;
            m_integration->wheel(m_integration->cursorPos(), QPoint(), angle, m_keyboard->modifiers());
        }
    }
    if (device->kinds & Touch)
        reportTouch(device);
}

void InputManager::reportTouch(Device *device) {
    std::map<int, Contact> down; // by tracking id
    if (device->protocolA) {
        int index = 0;
        for (Contact contact : device->protocolAContacts) {
            if (contact.trackingId < 0)
                contact.trackingId = index; // protocol A without tracking: the order of the contacts
            ++index;
            down[contact.trackingId] = contact;
        }
        device->protocolAContacts.clear();
    } else {
        bool anyChange = false;
        for (auto &[slot, contact] : device->contactSlots) {
            anyChange = anyChange || contact.changed;
            contact.changed = false;
            if (contact.trackingId >= 0)
                down[device->multiTouch ? contact.trackingId : 0] = contact;
        }
        if (!anyChange)
            return;
    }

    const QRect screen = m_integration->screen()->geometry();
    QList<QFbTouchPoint> points;
    std::map<int, QPointF> reported;
    for (const auto &[id, contact] : down) {
        const QPointF normalized(device->touchX.normalize(contact.x), device->touchY.normalize(contact.y));
        const QPointF t = transformTouch(normalized, m_touchOptions);
        const QPointF position(screen.left() + t.x() * screen.width(), screen.top() + t.y() * screen.height());
        QFbTouchPoint point;
        point.id = id;
        point.position = position;
        point.pressure = device->pressureAxis.known() ? device->pressureAxis.normalize(contact.pressure) : 1.0;
        const auto before = device->reported.find(id);
        if (before == device->reported.end())
            point.state = QEventPoint::Pressed;
        else if (before->second != position)
            point.state = QEventPoint::Updated;
        else
            point.state = QEventPoint::Stationary;
        points.append(point);
        reported[id] = position;
    }
    for (const auto &[id, position] : device->reported) {
        if (reported.count(id))
            continue;
        QFbTouchPoint point;
        point.id = id;
        point.position = position;
        point.pressure = 0.0;
        point.state = QEventPoint::Released;
        points.append(point);
    }
    device->reported = std::move(reported);
    const bool changed = std::any_of(points.begin(), points.end(),
                                     [](const QFbTouchPoint &p) { return p.state != QEventPoint::Stationary; });
    if (changed)
        m_integration->touch(points, m_keyboard->modifiers());
}

} // namespace QtEvdevPrivate
