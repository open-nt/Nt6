// MIT License - see LICENSE
//
// ntinstallerbase: the program that every installer and maintenance tool is. ntbinarycreator puts the data of an
// installer behind a copy of it; an installation keeps another copy as its maintenance tool, with the data beside
// it. It is driven by its wizard, or without a window from the command line with the commands of the Qt Installer
// Framework.
#include <QtCore/qcoreapplication.h>
#include <QtCore/qfileinfo.h>
#include <QtCore/qstringlist.h>
#include <QtInstaller/packagemanagercore.h>

#ifdef NT_INSTALLER_GUI
#include <QtInstallerGui/packagemanagergui.h>
#include <QtWidgets/qapplication.h>
#endif

#include <cstdio>
#include <memory>

using QInstaller::PackageManagerCore;

namespace {

void out(FILE *stream, const QString &text) { std::fputs((text + QLatin1Char('\n')).toUtf8().constData(), stream); }

void usage(FILE *stream, const QString &program) {
    out(stream,
        QStringLiteral("Usage: ") + program + QStringLiteral(" [options] <command> [arguments] [key=value ...]"));
    out(stream, QStringLiteral("\nCommands:\n"
                               "  in, install [components]   Install the named components, or the default ones.\n"
                               "  rm, remove [components]    Remove the named components, or the whole installation.\n"
                               "  pr, purge                  Remove the installation and its whole directory.\n"
                               "  li, list [regexp]          List the installed components (maintenance tool).\n"
                               "  se, search [regexp]        List the components that can be installed.\n"
                               "  ch, check-updates          Not supported yet: needs a repository.\n"
                               "  up, update [components]    Not supported yet: needs a repository.\n"
                               "  co, create-offline         Not supported yet: needs a repository.\n"
                               "\nOptions:\n"
                               "  -t, --root <directory>     Install into this directory.\n"
                               "  --al, --accept-licenses    Accept all licenses without asking.\n"
                               "  -c, --confirm-command      Do not ask whether to go on.\n"
                               "  --am, --accept-messages    Accepted for compatibility.\n"
                               "  --rm, --reject-messages    Accepted for compatibility.\n"
                               "  --da, --default-answer     Accepted for compatibility.\n"
                               "  -v, --verbose              Print each step.\n"
                               "  --version                  Print the version.\n"
                    "  --framework-version        Print the version of the Qt Installer Framework that is followed.\n"
                               "  -h, --help                 Print this help.\n"
                               "\nA key=value argument sets a variable of the installer, such as TargetDir."));
}

// True if the arguments name a command: then there is no wizard and no window system is needed.
bool hasCommand(int argc, char **argv) {
    for (int i = 1; i < argc; ++i) {
        const QString a = QString::fromLocal8Bit(argv[i]);
        if (a == QLatin1String("-t") || a == QLatin1String("--root")) {
            ++i;
        } else if (a == QLatin1String("-h") || a == QLatin1String("--help") || a == QLatin1String("--version") ||
                   a == QLatin1String("--framework-version")) {
            return true;
        } else if (!a.startsWith(QLatin1Char('-')) && !a.contains(QLatin1Char('='))) {
            return true;
        }
    }
    return false;
}

} // namespace

int main(int argc, char **argv) {
    std::unique_ptr<QCoreApplication> app;
    bool wizard = false;
#ifdef NT_INSTALLER_GUI
    // The wizard needs a window system; without one the commands are all there is.
    wizard = !hasCommand(argc, argv) &&
             (qEnvironmentVariableIsSet("DISPLAY") || qEnvironmentVariableIsSet("WAYLAND_DISPLAY") ||
              qEnvironmentVariableIsSet("QT_QPA_PLATFORM"));
    if (wizard)
        app = std::make_unique<QApplication>(argc, argv);
#endif
    if (!app)
        app = std::make_unique<QCoreApplication>(argc, argv);
    const QStringList arguments = QCoreApplication::arguments();
    const QString program = QFileInfo(arguments.value(0)).fileName();

    QString command;
    QStringList names;
    QStringList assignments;
    QString root;
    bool acceptLicenses = false;
    bool confirmCommand = false;
    bool verbose = false;
    for (qsizetype i = 1; i < arguments.size(); ++i) {
        const QString &a = arguments.at(i);
        if (a == QLatin1String("-h") || a == QLatin1String("--help")) {
            usage(stdout, program);
            return 0;
        }
        if (a == QLatin1String("--version")) {
            out(stdout, QStringLiteral("ntinstallerbase " NT_VERSION_STRING));
            return 0;
        }
        if (a == QLatin1String("--framework-version")) {
            // the version of the Qt Installer Framework whose files and options are followed
            out(stdout, QStringLiteral("4.6.1"));
            return 0;
        }
        if (a == QLatin1String("-t") || a == QLatin1String("--root")) {
            if (++i >= arguments.size()) {
                out(stderr, a + QStringLiteral(" needs a directory."));
                return 1;
            }
            root = arguments.at(i);
        } else if (a == QLatin1String("--al") || a == QLatin1String("--accept-licenses")) {
            acceptLicenses = true;
        } else if (a == QLatin1String("-c") || a == QLatin1String("--confirm-command")) {
            confirmCommand = true;
        } else if (a == QLatin1String("-v") || a == QLatin1String("-d") || a == QLatin1String("--verbose")) {
            verbose = true;
        } else if (a == QLatin1String("--am") || a == QLatin1String("--accept-messages") ||
                   a == QLatin1String("--rm") || a == QLatin1String("--reject-messages") ||
                   a == QLatin1String("--da") || a == QLatin1String("--default-answer")) {
            continue;
        } else if (a.startsWith(QLatin1Char('-'))) {
            out(stderr, QStringLiteral("Unknown option ") + a);
            return 1;
        } else if (command.isEmpty()) {
            command = a;
        } else if (a.contains(QLatin1Char('='))) {
            assignments.append(a);
        } else {
            names.append(a);
        }
    }

    PackageManagerCore core;
    if (verbose) {
        QObject::connect(&core, &PackageManagerCore::detailTextChanged, [](const QString &text) { out(stdout, text); });
    }
    if (!core.load()) {
        out(stderr, core.error());
        return 1;
    }
    if (!root.isEmpty())
        core.setValue(QStringLiteral("TargetDir"), QFileInfo(root).absoluteFilePath());
    for (const QString &assignment : std::as_const(assignments)) {
        const qsizetype eq = assignment.indexOf(QLatin1Char('='));
        core.setValue(assignment.left(eq), assignment.mid(eq + 1));
    }
    if (acceptLicenses)
        core.setAutoAcceptLicenses();
    if (confirmCommand)
        core.setAutoConfirmCommand();

    const auto is = [&](const char *shortName, const char *longName) {
        return command == QLatin1String(shortName) || command == QLatin1String(longName);
    };
    PackageManagerCore::Status status = PackageManagerCore::Failure;
    if (command.isEmpty()) {
#ifdef NT_INSTALLER_GUI
        if (wizard) {
            QInstaller::PackageManagerGui gui(&core);
            gui.show();
            QCoreApplication::exec();
            return core.status() == PackageManagerCore::Success ? 0 : 1;
        }
#endif
        out(stderr, QStringLiteral("There is no window system for the wizard: give a command.\n"));
        usage(stderr, program);
        return 1;
    }
    if (is("in", "install")) {
        status =
            names.isEmpty() ? core.installDefaultComponentsSilently() : core.installSelectedComponentsSilently(names);
    } else if (is("rm", "remove")) {
        if (names.isEmpty()) {
            status = core.removeInstallationSilently();
        } else {
            core.setPackageManager();
            status = core.uninstallComponentsSilently(names);
        }
    } else if (is("pr", "purge")) {
        core.setPurge(true);
        status = core.removeInstallationSilently();
    } else if (is("li", "list")) {
        if (core.isInstaller()) {
            out(stderr,
                QStringLiteral("list shows what is installed and works in the maintenance tool; use search here."));
            return 1;
        }
        core.listInstalledPackages(names.value(0));
        return 0;
    } else if (is("se", "search")) {
        core.listAvailablePackages(names.value(0));
        return 0;
    } else if (is("ch", "check-updates") || is("up", "update") || is("co", "create-offline")) {
        out(stderr, command + QStringLiteral(" needs a repository, which is not supported yet."));
        return 1;
    } else {
        out(stderr, QStringLiteral("Unknown command ") + command + QLatin1Char('\n'));
        usage(stderr, program);
        return 1;
    }
    if (status != PackageManagerCore::Success) {
        out(stderr, core.error());
        return 1;
    }
    return 0;
}
