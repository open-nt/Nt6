// MIT License - see LICENSE
#include <QtInstaller/settings.h>

#include <QtCore/qdir.h>
#include <QtCore/qfile.h>
#include <QtCore/qfileinfo.h>
#include <QtCore/qxmlstream.h>

namespace QInstaller {

/*!
    \class QInstaller::Settings
    \inmodule NtInstaller
    \since 6.3
    \brief The Settings class holds what the \c config.xml of an installer says.

    The configuration file names the product and tells the installer where to put it, what the maintenance tool is
    called and how the wizard looks. Each element with plain text is a value, read with value() or with the
    function named after it:

    \code
    QString error;
    const QInstaller::Settings settings = QInstaller::Settings::fromFileAndPrefix("config/config.xml", "config", &error);
    if (!settings.isValid())
        qWarning() << error;
    qDebug() << settings.applicationName() << settings.version() << settings.targetDir();
    \endcode

    \differences
    fromFileAndPrefix() reports a problem through its \a error argument and an invalid object and does not throw;
    there is no \c ParseMode. fromData(), isValid(), keys(), prefix() and fileKeys() are additions of Nt. The
    repositories of \c{<RemoteRepositories>} are kept as a list of maps under the key \c RemoteRepositories; there
    are no \c Repository objects, no proxy settings and no functions for the repository categories yet. Of the
    elements that describe the look of the wizard, only those with a function here are named; the others are
    still read and returned by value().
    \enddifferences
*/

/*!
    Constructs invalid settings without values.
*/
Settings::Settings() = default;

/*!
    Reads the configuration file \a path. A file that the configuration names with a relative path, such as its
    \c{<Logo>}, is looked for in the directory \a prefix. Returns invalid settings and sets \a error, when it is
    given, if the file cannot be read, is not a configuration file or lacks its \c{<Name>} or \c{<Version>}.

    \sa fromData(), isValid()
*/
Settings Settings::fromFileAndPrefix(const QString &path, const QString &prefix, QString *error) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        if (error != nullptr)
            *error = QStringLiteral("Cannot read ") + path + QLatin1String(": ") + file.errorString();
        return Settings();
    }
    QString problem;
    Settings settings = fromData(file.readAll(), prefix, &problem);
    if (!settings.isValid() && error != nullptr)
        *error = path + QLatin1String(": ") + problem;
    return settings;
}

/*!
    Reads a configuration from \a data, the content of a \c config.xml. \a prefix and \a error are those of
    fromFileAndPrefix().
*/
Settings Settings::fromData(const QByteArray &data, const QString &prefix, QString *error) {
    QString dummy;
    if (error == nullptr)
        error = &dummy;
    Settings s;
    s.m_prefix = prefix;
    QXmlStreamReader xml(data);
    if (!xml.readNextStartElement() || xml.name() != QLatin1String("Installer")) {
        *error = QStringLiteral("the root element is not <Installer>.");
        return Settings();
    }
    while (xml.readNextStartElement()) {
        const QString element = xml.name().toString();
        if (element == QLatin1String("RunProgramArguments")) {
            QStringList arguments;
            while (xml.readNextStartElement()) {
                if (xml.name() == QLatin1String("Argument"))
                    arguments.append(xml.readElementText());
                else
                    xml.skipCurrentElement();
            }
            s.m_values.insert(element, arguments);
        } else if (element == QLatin1String("RemoteRepositories")) {
            QVariantList repositories;
            while (xml.readNextStartElement()) {
                if (xml.name() != QLatin1String("Repository")) {
                    xml.skipCurrentElement();
                    continue;
                }
                QVariantMap repository;
                while (xml.readNextStartElement()) {
                    const QString key = xml.name().toString();
                    repository.insert(key, xml.readElementText().trimmed());
                }
                repositories.append(repository);
            }
            s.m_values.insert(element, repositories);
        } else {
            s.m_values.insert(element, xml.readElementText(QXmlStreamReader::IncludeChildElements).trimmed());
        }
    }
    if (xml.hasError()) {
        *error = xml.errorString();
        return Settings();
    }
    for (const char *key : {"Name", "Version"}) {
        if (s.m_values.value(QLatin1String(key)).toString().isEmpty()) {
            *error = QStringLiteral("<") + QLatin1String(key) + QStringLiteral("> is missing.");
            return Settings();
        }
    }
    s.m_valid = true;
    return s;
}

/*!
    \fn bool QInstaller::Settings::isValid() const

    Returns \c true if the settings were read from a configuration; otherwise returns \c false.
*/

/*!
    \fn QString QInstaller::Settings::prefix() const

    Returns the directory in which the files that the configuration names are looked for.
*/

/*!
    Returns the value of the element \a key of the configuration, or \a defaultValue if the configuration does not
    have it. \c RunProgramArguments is a QStringList, \c RemoteRepositories a list of maps, everything else a string.

    \sa setValue(), containsValue()
*/
QVariant Settings::value(const QString &key, const QVariant &defaultValue) const {
    return m_values.value(key, defaultValue);
}

/*!
    Sets the value of \a key to \a value.

    \sa value()
*/
void Settings::setValue(const QString &key, const QVariant &value) { m_values.insert(key, value); }

/*!
    Returns \c true if the configuration has the element \a key; otherwise returns \c false.
*/
bool Settings::containsValue(const QString &key) const { return m_values.contains(key); }

/*!
    Returns the names of the elements that the configuration has, in no particular order.
*/
QStringList Settings::keys() const { return m_values.keys(); }

/*!
    Returns the name of the product, the \c{<Name>} element.
*/
QString Settings::applicationName() const { return m_values.value(QStringLiteral("Name")).toString(); }

/*!
    Returns the version of the product, the \c{<Version>} element.
*/
QString Settings::version() const { return m_values.value(QStringLiteral("Version")).toString(); }

/*!
    Returns the title of the installer, the \c{<Title>} element.
*/
QString Settings::title() const { return m_values.value(QStringLiteral("Title")).toString(); }

/*!
    Returns the publisher of the product, the \c{<Publisher>} element.
*/
QString Settings::publisher() const { return m_values.value(QStringLiteral("Publisher")).toString(); }

/*!
    Returns the address of the product's web site, the \c{<ProductUrl>} element.
*/
QString Settings::url() const { return m_values.value(QStringLiteral("ProductUrl")).toString(); }

/*!
    Returns the directory that the installer proposes, the \c{<TargetDir>} element, with its variables such as
    \c{@HomeDir@} not yet replaced. Without the element this is \c{@RootDir@InstallationDirectory}.

    \sa adminTargetDir()
*/
QString Settings::targetDir() const {
    return m_values.value(QStringLiteral("TargetDir"), QStringLiteral("@RootDir@InstallationDirectory")).toString();
}

/*!
    Returns the directory that the installer proposes when it runs with administrator rights, the
    \c{<AdminTargetDir>} element, or targetDir() without it.
*/
QString Settings::adminTargetDir() const {
    return m_values.value(QStringLiteral("AdminTargetDir"), targetDir()).toString();
}

/*!
    Returns the name of the program group in the Windows Start menu, the \c{<StartMenuDir>} element.
*/
QString Settings::startMenuDir() const { return m_values.value(QStringLiteral("StartMenuDir")).toString(); }

/*!
    Returns the file name of the maintenance tool, without a directory: the \c{<MaintenanceToolName>} element, or
    \c maintenancetool.
*/
QString Settings::maintenanceToolName() const {
    return m_values.value(QStringLiteral("MaintenanceToolName"), QStringLiteral("maintenancetool")).toString();
}

/*!
    Returns the file name of the settings of the maintenance tool: the \c{<MaintenanceToolIniFile>} element, or
    maintenanceToolName() followed by \c{.ini}.
*/
QString Settings::maintenanceToolIniFile() const {
    return m_values.value(QStringLiteral("MaintenanceToolIniFile"), maintenanceToolName() + QStringLiteral(".ini"))
        .toString();
}

/*!
    Returns \c false if \c{<RemoveTargetDir>} is \c false, which keeps the target directory when the product is
    removed; otherwise returns \c true.
*/
bool Settings::removeTargetDir() const {
    return m_values.value(QStringLiteral("RemoveTargetDir"), QStringLiteral("true")).toString().toLower() !=
           QLatin1String("false");
}

/*!
    Returns the program that the last page of the installer offers to start, the \c{<RunProgram>} element.

    \sa runProgramArguments(), runProgramDescription()
*/
QString Settings::runProgram() const { return m_values.value(QStringLiteral("RunProgram")).toString(); }

/*!
    Returns the arguments for runProgram(), the \c{<Argument>} elements of \c{<RunProgramArguments>}.
*/
QStringList Settings::runProgramArguments() const {
    return m_values.value(QStringLiteral("RunProgramArguments")).toStringList();
}

/*!
    Returns the text beside the check box that starts runProgram(), the \c{<RunProgramDescription>} element.
*/
QString Settings::runProgramDescription() const {
    return m_values.value(QStringLiteral("RunProgramDescription")).toString();
}

/*!
    Returns the path of the control script, the \c{<ControlScript>} element, or an empty string.
*/
QString Settings::controlScript() const { return path(QStringLiteral("ControlScript")); }

/*!
    Returns \c false if \c{<AllowSpaceInPath>} is \c false; otherwise returns \c true: the target directory may
    have spaces in its path.
*/
bool Settings::allowSpaceInPath() const {
    return m_values.value(QStringLiteral("AllowSpaceInPath"), QStringLiteral("true")).toString().toLower() !=
           QLatin1String("false");
}

/*!
    Returns \c true if \c{<AllowNonAsciiCharacters>} is \c true, which lets the target directory have characters
    outside ASCII in its path; otherwise returns \c false.
*/
bool Settings::allowNonAsciiCharacters() const {
    return m_values.value(QStringLiteral("AllowNonAsciiCharacters")).toString().toLower() == QLatin1String("true");
}

/*!
    Returns the style of the wizard, the \c{<WizardStyle>} element: \c Modern, \c Classic, \c Mac or \c Aero, or
    an empty string for the default of the platform.
*/
QString Settings::wizardStyle() const { return m_values.value(QStringLiteral("WizardStyle")).toString(); }

/*!
    Returns the path of the logo of the wizard, the \c{<Logo>} element, or an empty string.
*/
QString Settings::logo() const { return path(QStringLiteral("Logo")); }

/*!
    Returns the path of the watermark of the wizard, the \c{<Watermark>} element, or an empty string.
*/
QString Settings::watermark() const { return path(QStringLiteral("Watermark")); }

/*!
    Returns the path of the banner of the wizard, the \c{<Banner>} element, or an empty string.
*/
QString Settings::banner() const { return path(QStringLiteral("Banner")); }

/*!
    Returns the path of the background picture of the wizard, the \c{<Background>} element, or an empty string.
*/
QString Settings::background() const { return path(QStringLiteral("Background")); }

/*!
    Returns the path of the style sheet of the wizard, the \c{<StyleSheet>} element, or an empty string.
*/
QString Settings::styleSheet() const { return path(QStringLiteral("StyleSheet")); }

/*!
    Returns the names of the elements whose value is a file that belongs to the installer, such as \c Logo and
    \c ControlScript. \c ntbinarycreator puts these files into the installer.
*/
QStringList Settings::fileKeys() {
    return {QStringLiteral("Logo"),
            QStringLiteral("Watermark"),
            QStringLiteral("Banner"),
            QStringLiteral("Background"),
            QStringLiteral("StyleSheet"),
            QStringLiteral("ControlScript"),
            QStringLiteral("PageListPixmap"),
            QStringLiteral("InstallerApplicationIcon"),
            QStringLiteral("InstallerWindowIcon")};
}

QString Settings::path(const QString &key) const {
    QString file = m_values.value(key).toString();
    if (file.isEmpty() || QDir::isAbsolutePath(file) || file.startsWith(QLatin1Char(':')))
        return file;
    return m_prefix.isEmpty() ? file : m_prefix + QLatin1Char('/') + file;
}

} // namespace QInstaller
