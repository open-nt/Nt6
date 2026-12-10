// MIT License - see LICENSE
#include <QtInstaller/operation.h>

#include "packagemanagercore_p.h"

#include <algorithm>
#include <climits>
#include <map>
#include <mutex>

namespace QInstaller {

namespace {

using Factory = std::function<Operation *(PackageManagerCore *)>;

std::map<QString, Factory> &registry() {
    static std::map<QString, Factory> map;
    return map;
}

std::mutex &registryMutex() {
    static std::mutex mutex;
    return mutex;
}

void ensureBuiltins() {
    static std::once_flag once;
    std::call_once(once, [] { registerBuiltinOperations(); });
}

} // namespace

/*!
    \class QInstaller::Operation
    \inmodule NtInstaller
    \since 6.3
    \brief The Operation class is one step of an installation that can be undone.

    An installer does its work as a list of operations: extract an archive, copy a file, write a setting, run a
    program. Each has a name and a list of arguments, is performed when its component is installed and undone
    when the component is removed, or right away if a later operation of the same installation fails.

    The operations that come with Nt Installer are \c Copy, \c Move, \c SimpleMoveFile, \c Delete, \c Mkdir,
    \c Rmdir, \c AppendFile, \c PrependFile, \c Replace, \c LineReplace, \c Execute, \c ConsumeOutput, \c Extract,
    \c CreateLink, \c CopyDirectory, \c Settings, \c License and \c MinimumProgress, with the arguments that the Qt
    Installer Framework documents. A component adds them with Component::addOperation() or lists them in the
    \c{<Operations>} element of its \c package.xml.

    An operation of your own derives from this class, sets its name in its constructor and is registered once:

    \code
    class Touch : public QInstaller::Operation {
    public:
        explicit Touch(QInstaller::PackageManagerCore *core) : Operation(core) { setName("Touch"); }
        bool performOperation() override {
            if (!checkArgumentCount(1, 1, "<file>"))
                return false;
            QFile file(arguments().at(0));
            return file.open(QIODevice::WriteOnly | QIODevice::Append);
        }
        bool undoOperation() override { return QFile::remove(arguments().at(0)); }
    };

    QInstaller::Operation::registerOperation<Touch>("Touch");
    \endcode

    What undoOperation() needs to know is kept with setValue(): the values are saved with the installation and
    given back to the operation before it is undone, in a later run of the maintenance tool. Values are saved as
    a QString or a QStringList.

    \differences
    In Qt this is \c KDUpdater::UpdateOperation, which \c QInstaller::Operation names; the factory is this class's
    create() and registerOperation() here, not \c KDUpdater::UpdateOperationFactory. There is no \c toXml() and
    \c fromXml(), no \c sizeHint(), no \c group() and no \c requiresUnreplacedVariables(). \c CreateShortcut,
    \c CreateDesktopEntry, \c InstallIcons, \c RegisterFileType, \c EnvironmentVariable, \c GlobalConfig and
    \c FakeStopProcessForUpdate are not there yet. A file that an operation replaces or deletes is put back if the
    installation fails, and not when the component is removed later. An elevated operation runs with the rights
    of the installer.
    \enddifferences

    \sa QInstaller::Component::addOperation()
*/

/*!
    \enum QInstaller::Operation::Error

    The kind of failure of an operation.

    \value NoError The operation did not fail.
    \value InvalidArguments The arguments are not those the operation takes.
    \value UserDefinedError The operation failed while it ran; errorString() says how.
*/

/*!
    \enum QInstaller::Operation::OperationType

    The phases of an operation.

    \value Backup backup() saves what the operation is about to change.
    \value Perform performOperation() does the work.
    \value Undo undoOperation() takes it back.
*/

/*!
    Constructs an operation that belongs to the package manager \a core.
*/
Operation::Operation(PackageManagerCore *core) : m_core(core) {}

/*!
    Destroys the operation.
*/
Operation::~Operation() = default;

/*!
    \fn QString QInstaller::Operation::name() const

    Returns the name of the operation, such as \c Extract.

    \sa setName()
*/

/*!
    \fn void QInstaller::Operation::setName(const QString &name)

    Sets the name of the operation to \a name. A subclass calls this in its constructor.
*/

/*!
    \fn QStringList QInstaller::Operation::arguments() const

    Returns the arguments of the operation.

    \sa setArguments()
*/

/*!
    \fn void QInstaller::Operation::setArguments(const QStringList &arguments)

    Sets the arguments of the operation to \a arguments. The installer replaces variables such as
    \c{@TargetDir@} in them before it performs the operation.
*/

/*!
    Returns the value of the argument that starts with \a key and an equals sign, such as
    \c{workingdirectory=/tmp}, or \a defaultValue if no argument does.
*/
QString Operation::argumentKeyValue(const QString &key, const QString &defaultValue) const {
    const QString start = key + QLatin1Char('=');
    for (const QString &argument : m_arguments) {
        if (argument.startsWith(start))
            return argument.mid(start.size());
    }
    return defaultValue;
}

/*!
    Saves what performOperation() is about to change, so that undoOperation() can put it back. The installer
    calls this before performOperation(). The default implementation does nothing.
*/
void Operation::backup() {}

/*!
    \fn bool QInstaller::Operation::performOperation()

    Does the work of the operation. Returns \c true if it succeeded; otherwise calls setError() and returns
    \c false.
*/

/*!
    \fn bool QInstaller::Operation::undoOperation()

    Takes back what performOperation() did. Returns \c true if it succeeded; otherwise returns \c false.
*/

/*!
    Returns \c true if the operation can be performed. The default implementation returns \c true.
*/
bool Operation::testOperation() { return true; }

/*!
    \fn int QInstaller::Operation::error() const

    Returns the kind of the last failure, a value of \l Error, or \c NoError.

    \sa errorString(), setError()
*/

/*!
    \fn QString QInstaller::Operation::errorString() const

    Returns a text that describes the last failure.
*/

/*!
    \fn bool QInstaller::Operation::hasValue(const QString &name) const

    Returns \c true if the operation has a value called \a name; otherwise returns \c false.
*/

/*!
    \fn QVariant QInstaller::Operation::value(const QString &name) const

    Returns the value called \a name, or an invalid QVariant.

    \sa setValue()
*/

/*!
    \fn void QInstaller::Operation::setValue(const QString &name, const QVariant &value)

    Sets the value called \a name to \a value. The values of a performed operation are saved with the
    installation.
*/

/*!
    \fn void QInstaller::Operation::clearValue(const QString &name)

    Removes the value called \a name.
*/

/*!
    \fn QHash<QString, QVariant> QInstaller::Operation::values() const

    Returns all values of the operation.
*/

/*!
    \fn QInstaller::PackageManagerCore *QInstaller::Operation::packageManager() const

    Returns the package manager that the operation belongs to, or \c nullptr.
*/

/*!
    Sets the failure of the operation to \a error, a value of \l Error, described by \a errorString.
*/
void Operation::setError(int error, const QString &errorString) {
    m_error = error;
    m_errorString = errorString;
}

/*!
    Returns \c true if the number of arguments is at least \a minimum and at most \a maximum. Otherwise sets the
    error to \c InvalidArguments with a text that shows \a syntax, the arguments the operation takes, and
    returns \c false.
*/
bool Operation::checkArgumentCount(int minimum, int maximum, const QString &syntax) {
    const qsizetype count = m_arguments.size();
    if (count >= minimum && count <= maximum)
        return true;
    QString text = QStringLiteral("Invalid arguments in ") + m_name + QStringLiteral(": ") + QString::number(count) +
                   QStringLiteral(" arguments given, ");
    if (minimum == maximum)
        text += QStringLiteral("exactly ") + QString::number(minimum);
    else if (maximum == INT_MAX)
        text += QStringLiteral("at least ") + QString::number(minimum);
    else
        text += QString::number(minimum) + QStringLiteral(" to ") + QString::number(maximum);
    text += QStringLiteral(" expected");
    if (!syntax.isEmpty())
        text += QStringLiteral(" (") + syntax + QLatin1Char(')');
    setError(InvalidArguments, text + QLatin1Char('.'));
    return false;
}

/*!
    Returns a new operation of the kind registered as \a name for the package manager \a core, or \c nullptr if
    there is none of that name. The caller owns the operation.

    \sa registerOperation(), registeredOperations()
*/
Operation *Operation::create(const QString &name, PackageManagerCore *core) {
    ensureBuiltins();
    Factory factory;
    {
        const std::lock_guard<std::mutex> lock(registryMutex());
        const auto it = registry().find(name);
        if (it == registry().end())
            return nullptr;
        factory = it->second;
    }
    return factory(core);
}

/*!
    Returns the names of the operations that create() can make, sorted.
*/
QStringList Operation::registeredOperations() {
    ensureBuiltins();
    QStringList names;
    const std::lock_guard<std::mutex> lock(registryMutex());
    for (const auto &entry : registry())
        names.append(entry.first);
    return names;
}

/*!
    Registers \a factory as the maker of the operations called \a name. A name that is registered already gets
    the new factory.
*/
void Operation::registerOperation(const QString &name,
                                  const std::function<Operation *(PackageManagerCore *)> &factory) {
    const std::lock_guard<std::mutex> lock(registryMutex());
    registry()[name] = factory;
}

/*!
    \fn template <typename T> void QInstaller::Operation::registerOperation(const QString &name)
    \overload

    Registers the class \c T, which has a constructor that takes a PackageManagerCore pointer, as the operation
    called \a name.
*/

} // namespace QInstaller
