// MIT License - see LICENSE
#pragma once

#include <QtCore/qnamespace.h>
#include <QtCore/qobject.h>
#include <QtCore/qpermissions.h>
#include <QtCore/qstandardpaths.h>
#include <QtCore/qstring.h>
#include <QtCore/qtimer.h>
#include <QtCore/qurl.h>
#include <QtCore/qvariant.h>
#include <QtQml/qqmlparserstatus.h>

#include <memory>

class QSettings;

// The QtCore module of QML (Qt6::QmlCore): Settings, StandardPaths and the permission types.

// Settings: keeps the properties declared on it in QSettings, read back when the document is loaded again.
class QQmlSettings : public QObject, public QQmlParserStatus {
    Q_OBJECT
    Q_PROPERTY(QString category READ category WRITE setCategory NOTIFY categoryChanged)
    Q_PROPERTY(QUrl location READ location WRITE setLocation NOTIFY locationChanged)

public:
    explicit QQmlSettings(QObject *parent = nullptr);
    ~QQmlSettings() override;

    QString category() const { return m_category; }
    void setCategory(const QString &category);
    QUrl location() const { return m_location; }
    void setLocation(const QUrl &location);

    Q_INVOKABLE QVariant value(const QString &key, const QVariant &defaultValue = QVariant()) const;
    Q_INVOKABLE void setValue(const QString &key, const QVariant &value);
    Q_INVOKABLE void sync();

    void classBegin() override {}
    void componentComplete() override;

signals:
    void categoryChanged(const QString &arg) { emitSignal(&QQmlSettings::categoryChanged, arg); }
    void locationChanged(const QUrl &arg) { emitSignal(&QQmlSettings::locationChanged, arg); }

protected:
    bool event(QEvent *event) override;

private:
    QSettings *settings() const;
    // The settings to use changed: reads the declared properties from them.
    void reset();
    void load();
    void store();
    QString key(const QString &name) const;

    QString m_category;
    QUrl m_location;
    mutable std::unique_ptr<QSettings> m_settings;
    QTimer m_storeTimer;
    bool m_complete = false;
    bool m_loading = false;
};

// StandardPaths: the singleton that gives QStandardPaths to QML, with URLs rather than paths.
class QQmlStandardPaths : public QObject {
    Q_OBJECT

public:
    enum StandardLocation {
        DesktopLocation = QStandardPaths::DesktopLocation,
        DocumentsLocation = QStandardPaths::DocumentsLocation,
        FontsLocation = QStandardPaths::FontsLocation,
        ApplicationsLocation = QStandardPaths::ApplicationsLocation,
        MusicLocation = QStandardPaths::MusicLocation,
        MoviesLocation = QStandardPaths::MoviesLocation,
        PicturesLocation = QStandardPaths::PicturesLocation,
        TempLocation = QStandardPaths::TempLocation,
        HomeLocation = QStandardPaths::HomeLocation,
        AppLocalDataLocation = QStandardPaths::AppLocalDataLocation,
        CacheLocation = QStandardPaths::CacheLocation,
        GenericDataLocation = QStandardPaths::GenericDataLocation,
        RuntimeLocation = QStandardPaths::RuntimeLocation,
        ConfigLocation = QStandardPaths::ConfigLocation,
        DownloadLocation = QStandardPaths::DownloadLocation,
        GenericCacheLocation = QStandardPaths::GenericCacheLocation,
        GenericConfigLocation = QStandardPaths::GenericConfigLocation,
        AppDataLocation = QStandardPaths::AppDataLocation,
        AppConfigLocation = QStandardPaths::AppConfigLocation,
        PublicShareLocation = QStandardPaths::PublicShareLocation,
        TemplatesLocation = QStandardPaths::TemplatesLocation,
        StateLocation = QStandardPaths::StateLocation,
        GenericStateLocation = QStandardPaths::GenericStateLocation
    };
    Q_ENUM(StandardLocation)

    enum LocateOption { LocateFile = QStandardPaths::LocateFile, LocateDirectory = QStandardPaths::LocateDirectory };
    Q_ENUM(LocateOption)

    explicit QQmlStandardPaths(QObject *parent = nullptr) : QObject(parent) {}

    Q_INVOKABLE QString displayName(int type) const;
    Q_INVOKABLE QUrl findExecutable(const QString &executableName, const QStringList &paths = QStringList()) const;
    Q_INVOKABLE QUrl locate(int type, const QString &fileName, int options = LocateFile) const;
    Q_INVOKABLE QVariantList locateAll(int type, const QString &fileName, int options = LocateFile) const;
    Q_INVOKABLE QVariantList standardLocations(int type) const;
    Q_INVOKABLE QUrl writableLocation(int type) const;
};

// The base of the permission types: the status of a permission, and request() to ask for it.
class QQmlPermission : public QObject {
    Q_OBJECT
    Q_PROPERTY(Qt::PermissionStatus status READ status NOTIFY statusChanged)

public:
    explicit QQmlPermission(QObject *parent = nullptr) : QObject(parent) {}

    Qt::PermissionStatus status() const { return m_status; }
    Q_INVOKABLE void request();

signals:
    void statusChanged() { emitSignal(&QQmlPermission::statusChanged); }

protected:
    // The permission with the type's settings.
    virtual QPermission permission() const = 0;
    // Reads the status again, as the settings changed or a request was answered.
    void updateStatus();

private:
    Qt::PermissionStatus m_status = Qt::PermissionStatus::Undetermined;
};

class QQmlCameraPermission : public QQmlPermission {
    Q_OBJECT

public:
    explicit QQmlCameraPermission(QObject *parent = nullptr) : QQmlPermission(parent) { updateStatus(); }

protected:
    QPermission permission() const override { return QCameraPermission(); }
};

class QQmlMicrophonePermission : public QQmlPermission {
    Q_OBJECT

public:
    explicit QQmlMicrophonePermission(QObject *parent = nullptr) : QQmlPermission(parent) { updateStatus(); }

protected:
    QPermission permission() const override { return QMicrophonePermission(); }
};

class QQmlBluetoothPermission : public QQmlPermission {
    Q_OBJECT
    Q_PROPERTY(
        int communicationModes READ communicationModes WRITE setCommunicationModes NOTIFY communicationModesChanged)

public:
    enum CommunicationMode {
        Access = QBluetoothPermission::Access,
        Advertise = QBluetoothPermission::Advertise,
        Default = QBluetoothPermission::Default
    };
    Q_ENUM(CommunicationMode)

    explicit QQmlBluetoothPermission(QObject *parent = nullptr) : QQmlPermission(parent) { updateStatus(); }

    int communicationModes() const { return m_modes; }
    void setCommunicationModes(int modes);

signals:
    void communicationModesChanged() { emitSignal(&QQmlBluetoothPermission::communicationModesChanged); }

protected:
    QPermission permission() const override;

private:
    int m_modes = Default;
};

class QQmlLocationPermission : public QQmlPermission {
    Q_OBJECT
    Q_PROPERTY(Accuracy accuracy READ accuracy WRITE setAccuracy NOTIFY accuracyChanged)
    Q_PROPERTY(Availability availability READ availability WRITE setAvailability NOTIFY availabilityChanged)

public:
    enum Accuracy { Approximate = QLocationPermission::Approximate, Precise = QLocationPermission::Precise };
    Q_ENUM(Accuracy)
    enum Availability { WhenInUse = QLocationPermission::WhenInUse, Always = QLocationPermission::Always };
    Q_ENUM(Availability)

    explicit QQmlLocationPermission(QObject *parent = nullptr) : QQmlPermission(parent) { updateStatus(); }

    Accuracy accuracy() const { return m_accuracy; }
    void setAccuracy(Accuracy accuracy);
    Availability availability() const { return m_availability; }
    void setAvailability(Availability availability);

signals:
    void accuracyChanged() { emitSignal(&QQmlLocationPermission::accuracyChanged); }
    void availabilityChanged() { emitSignal(&QQmlLocationPermission::availabilityChanged); }

protected:
    QPermission permission() const override;

private:
    Accuracy m_accuracy = Approximate;
    Availability m_availability = WhenInUse;
};

class QQmlCalendarPermission : public QQmlPermission {
    Q_OBJECT
    Q_PROPERTY(AccessMode accessMode READ accessMode WRITE setAccessMode NOTIFY accessModeChanged)

public:
    enum AccessMode { ReadOnly = QCalendarPermission::ReadOnly, ReadWrite = QCalendarPermission::ReadWrite };
    Q_ENUM(AccessMode)

    explicit QQmlCalendarPermission(QObject *parent = nullptr) : QQmlPermission(parent) { updateStatus(); }

    AccessMode accessMode() const { return m_mode; }
    void setAccessMode(AccessMode mode);

signals:
    void accessModeChanged() { emitSignal(&QQmlCalendarPermission::accessModeChanged); }

protected:
    QPermission permission() const override;

private:
    AccessMode m_mode = ReadOnly;
};

class QQmlContactsPermission : public QQmlPermission {
    Q_OBJECT
    Q_PROPERTY(AccessMode accessMode READ accessMode WRITE setAccessMode NOTIFY accessModeChanged)

public:
    enum AccessMode { ReadOnly = QContactsPermission::ReadOnly, ReadWrite = QContactsPermission::ReadWrite };
    Q_ENUM(AccessMode)

    explicit QQmlContactsPermission(QObject *parent = nullptr) : QQmlPermission(parent) { updateStatus(); }

    AccessMode accessMode() const { return m_mode; }
    void setAccessMode(AccessMode mode);

signals:
    void accessModeChanged() { emitSignal(&QQmlContactsPermission::accessModeChanged); }

protected:
    QPermission permission() const override;

private:
    AccessMode m_mode = ReadOnly;
};

namespace QtQmlPrivate {
class TypeRegistry;
// Adds the types of the QtCore module to the registry.
void registerCoreModule(TypeRegistry *registry);
} // namespace QtQmlPrivate
