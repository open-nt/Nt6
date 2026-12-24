// MIT License - see LICENSE
#pragma once

// The AT-SPI2 bridge of Nt's accessibility on Linux: it exports the tree of QAccessibleInterface objects on the
// desktop's accessibility bus, in the D-Bus interfaces of AT-SPI2 (org.a11y.atspi.*), and turns QAccessibleEvents
// into the AT-SPI2 event signals that screen readers such as Orca listen to.

#include <QtCore/qlist.h>
#include <QtCore/qmap.h>
#include <QtCore/qobject.h>
#include <QtCore/qpointer.h>
#include <QtCore/qstring.h>
#include <QtCore/qvariant.h>
#include <QtDBus/qdbusconnection.h>
#include <QtDBus/qdbusextratypes.h>
#include <QtDBus/qdbusvirtualobject.h>
#include <QtGui/qaccessible.h>

class QDBusArgument;

namespace QtPrivate {

// An AT-SPI2 object reference: (so), the bus name of the application and the path of the object.
struct AtSpiReference {
    QString service;
    QDBusObjectPath path;
};

// An AT-SPI2 relation: (ua(so)), its type and its targets.
struct AtSpiRelation {
    uint type = 0;
    QList<AtSpiReference> targets;
};

// An action as GetActions() returns it: (sss), the name, the description and the key binding.
struct AtSpiAction {
    QString name;
    QString description;
    QString keyBinding;
};

// A rectangle as GetExtents() returns it: (iiii).
struct AtSpiRect {
    int x = 0;
    int y = 0;
    int width = 0;
    int height = 0;
};

QDBusArgument &operator<<(QDBusArgument &argument, const AtSpiReference &reference);
const QDBusArgument &operator>>(const QDBusArgument &argument, AtSpiReference &reference);
QDBusArgument &operator<<(QDBusArgument &argument, const AtSpiRelation &relation);
const QDBusArgument &operator>>(const QDBusArgument &argument, AtSpiRelation &relation);
QDBusArgument &operator<<(QDBusArgument &argument, const AtSpiAction &action);
const QDBusArgument &operator>>(const QDBusArgument &argument, AtSpiAction &action);
QDBusArgument &operator<<(QDBusArgument &argument, const AtSpiRect &rect);
const QDBusArgument &operator>>(const QDBusArgument &argument, AtSpiRect &rect);

// The numbers of AT-SPI2: AtspiRole, and the AtspiStateType bits that GetState() returns.
uint atSpiRole(QAccessible::Role role, const QAccessible::State &state);
const char *atSpiRoleName(uint role);
QList<uint> atSpiStates(QAccessibleInterface *iface);

} // namespace QtPrivate

class QAtSpiBridge : public QDBusVirtualObject {
    Q_OBJECT
public:
    // `alwaysOn`: register even if the desktop does not say that an assistive technology runs.
    explicit QAtSpiBridge(bool alwaysOn, QObject *parent = nullptr);
    ~QAtSpiBridge() override;

    void notify(QAccessibleEvent *event);

    QString introspect(const QString &path) const override;
    bool handleMessage(const QDBusMessage &message, const QDBusConnection &connection) override;

    // The path of an interface on the accessibility bus.
    static QString pathOf(QAccessibleInterface *iface);
    static QString rootPath();

private slots:
    void statusChanged(const QString &interface, const QVariantMap &changed, const QStringList &invalidated);

private:
    void readStatus();
    void applyStatus(const QVariantMap &properties);
    void setEnabled(bool enabled);
    void connectToBus(const QString &address);
    void disconnectFromBus(bool now);
    void closeBus();

    QAccessibleInterface *interfaceOf(const QString &path) const;
    QtPrivate::AtSpiReference reference(QAccessibleInterface *iface) const;
    QtPrivate::AtSpiReference parentReference(QAccessibleInterface *iface) const;
    QVariant property(QAccessibleInterface *iface, const QString &interface, const QString &name) const;
    QVariantMap properties(QAccessibleInterface *iface, const QString &interface) const;
    QStringList interfaces(QAccessibleInterface *iface) const;
    QRect toCoordinates(QAccessibleInterface *iface, const QRect &screen, uint coordType) const;
    QPoint fromCoordinates(QAccessibleInterface *iface, const QPoint &point, uint coordType) const;

    bool accessible(QAccessibleInterface *iface, const QDBusMessage &message);
    bool application(const QDBusMessage &message);
    bool component(QAccessibleInterface *iface, const QDBusMessage &message);
    bool action(QAccessibleInterface *iface, const QDBusMessage &message);
    bool text(QAccessibleInterface *iface, const QDBusMessage &message);
    bool editableText(QAccessibleInterface *iface, const QDBusMessage &message);
    bool selection(QAccessibleInterface *iface, const QDBusMessage &message);
    bool propertiesCall(QAccessibleInterface *iface, const QDBusMessage &message);
    bool reply(const QDBusMessage &message, const QVariantList &arguments = QVariantList());
    bool error(const QDBusMessage &message, const QString &name, const QString &text);

    void emitEvent(QAccessibleInterface *iface, const char *interface, const char *name, const QString &detail,
                   int detail1, int detail2, const QVariant &value);
    void emitStateChanged(QAccessibleInterface *iface, const char *state, bool on);
    void trackWindow(QAccessibleInterface *iface);

    QDBusConnection m_session;
    QDBusConnection m_bus;
    QString m_busName;
    QtPrivate::AtSpiReference m_registry; // the parent of the root, which Embed returns
    int m_applicationId = 0;
    QAccessible::Id m_activeWindow = 0;
    bool m_alwaysOn = false;
    bool m_wanted = false;
    bool m_connected = false;
    bool m_open = false;
};
