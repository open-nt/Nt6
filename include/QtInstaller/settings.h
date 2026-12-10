// MIT License - see LICENSE
#pragma once

#include <QtCore/qhash.h>
#include <QtCore/qstring.h>
#include <QtCore/qstringlist.h>
#include <QtCore/qvariant.h>

namespace QInstaller {

class Settings {
public:
    Settings();

    static Settings fromFileAndPrefix(const QString &path, const QString &prefix, QString *error = nullptr);
    static Settings fromData(const QByteArray &data, const QString &prefix, QString *error = nullptr);

    bool isValid() const { return m_valid; }

    QVariant value(const QString &key, const QVariant &defaultValue = QVariant()) const;
    void setValue(const QString &key, const QVariant &value);
    bool containsValue(const QString &key) const;
    QStringList keys() const;

    QString applicationName() const;
    QString version() const;
    QString title() const;
    QString publisher() const;
    QString url() const;
    QString targetDir() const;
    QString adminTargetDir() const;
    QString startMenuDir() const;
    QString maintenanceToolName() const;
    QString maintenanceToolIniFile() const;
    bool removeTargetDir() const;
    QString runProgram() const;
    QStringList runProgramArguments() const;
    QString runProgramDescription() const;
    QString controlScript() const;
    bool allowSpaceInPath() const;
    bool allowNonAsciiCharacters() const;
    QString wizardStyle() const;
    QString logo() const;
    QString watermark() const;
    QString banner() const;
    QString background() const;
    QString styleSheet() const;

    QString prefix() const { return m_prefix; }
    static QStringList fileKeys();

private:
    QString path(const QString &key) const;

    QHash<QString, QVariant> m_values;
    QString m_prefix;
    bool m_valid = false;
};

} // namespace QInstaller
