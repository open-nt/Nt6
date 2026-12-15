// MIT License - see LICENSE
#include <QtInstaller/component.h>

#include "packagemanagercore_p.h"

#include <algorithm>

namespace QInstaller {

namespace {

QStringList splitList(const QString &text) {
    QStringList result;
    const QStringList parts = text.split(QLatin1Char(','));
    for (const QString &part : parts) {
        const QString trimmed = part.trimmed();
        if (!trimmed.isEmpty())
            result.append(trimmed);
    }
    return result;
}

bool isTrue(const QString &text) { return text.trimmed().toLower() == QLatin1String("true"); }

QStringList parameters(std::initializer_list<QString> list) {
    QStringList result(list);
    while (!result.isEmpty() && result.last().isNull())
        result.removeLast();
    return result;
}

} // namespace

/*!
    \class QInstaller::Component
    \inmodule NtInstaller
    \since 6.3
    \brief The Component class is one package that an installer can install.

    A component is made from a \c package.xml: it has a name such as \c com.vendor.product.docs, the values of
    that file (\c DisplayName, \c Version, \c Dependencies and so on, read with value()), the archives with its
    files, and the list of operations that install it. A component whose name continues the name of another one is
    its child: \c com.vendor.product.docs belongs to \c com.vendor.product.

    Components are made by PackageManagerCore, which also decides which of them are installed. The operations are
    made by createOperations() the first time they are needed: one \c Extract for each archive, which puts the
    files into \c{@TargetDir@}, a \c License operation for the license texts and the operations that the
    \c{<Operations>} element of the package lists.

    \differences
    Selection is a plain flag, isSelected(), set through PackageManagerCore::selectComponent() and
    PackageManagerCore::deselectComponent(); there is no check state and no tree model. Component scripts are not
    run yet, so \c{<Script>} is ignored, \c{<Default>script</Default>} counts as \c false, and the \c loaded()
    signal is emitted when the package has been read. \c{<Replaces>}, \c{<UserInterfaces>} and
    \c{<Translations>} are read and kept as values but have no effect. There are no downloadable archives,
    no \c addStopProcessForUpdateRequest() and no \c{createOperationsForPath()}. An elevated operation is added
    like any other and runs with the rights of the installer. Not implemented: \c isFromOnlineRepository(),
    \c updateRequested(), \c componentChangeRequested() and the functions for the pages of a component.
    \enddifferences

    \sa QInstaller::PackageManagerCore, QInstaller::Operation
*/

/*!
    Constructs a component of the package manager \a core, which becomes its parent object.
*/
Component::Component(PackageManagerCore *core) : QObject(core), d(std::make_unique<ComponentPrivate>()) {
    d->core = core;
}

/*!
    Destroys the component and its operations.
*/
Component::~Component() { qDeleteAll(d->operations); }

/*!
    Returns the name of the component.
*/
QString Component::name() const { return d->info.name(); }

/*!
    Returns the \c DisplayName of the component.
*/
QString Component::displayName() const { return d->info.values.value(QStringLiteral("DisplayName")); }

/*!
    Returns the package manager that the component belongs to.
*/
PackageManagerCore *Component::packageManagerCore() const { return d->core; }

/*!
    Returns the value of the element \a key of the component's \c package.xml, such as \c Version or
    \c Description, or \a defaultValue if the package does not have it.

    \sa setValue(), variables()
*/
QString Component::value(const QString &key, const QString &defaultValue) const {
    return d->info.values.value(key, defaultValue);
}

/*!
    Sets the value of \a key to \a value and emits valueChanged() if that changes it.
*/
void Component::setValue(const QString &key, const QString &value) {
    if (d->info.values.contains(key) && d->info.values.value(key) == value)
        return;
    d->info.values.insert(key, value);
    Q_EMIT valueChanged(key, value);
}

/*!
    Returns all values of the component.
*/
QHash<QString, QString> Component::variables() const { return d->info.values; }

/*!
    Returns the component that this one belongs to, or \c nullptr for a component at the top.
*/
Component *Component::parentComponent() const { return d->parent; }

/*!
    Returns the components that belong to this one, by descending \c SortingPriority and then by name.
*/
QList<Component *> Component::childComponents() const { return d->children; }

/*!
    Returns the components that this one needs, the entries of \c{<Dependencies>}. An entry is a name, or a name,
    a dash and a version that may start with \c{=}, \c{>}, \c{<}, \c{>=} or \c{<=}.

    \sa QInstaller::PackageManagerCore::versionMatches()
*/
QStringList Component::dependencies() const { return splitList(d->info.values.value(QStringLiteral("Dependencies"))); }

/*!
    Returns the entries of \c{<AutoDependOn>}: the component is installed by itself once all of them are.

    \sa isAutoDependOn()
*/
QStringList Component::autoDependencies() const {
    return splitList(d->info.values.value(QStringLiteral("AutoDependOn")));
}

/*!
    Returns the archives of the component, each as \c{installer://<name>/<version><archive>}, which is what the
    \c Extract operation takes.
*/
QStringList Component::archives() const {
    QStringList result;
    for (const QString &archive : std::as_const(d->info.archives))
        result.append(QStringLiteral("installer://") + name() + QLatin1Char('/') + d->info.version() + archive);
    return result;
}

/*!
    Returns the licenses of the component by their names. Each is a map with the file name under \c file and the
    text under \c content.
*/
QHash<QString, QVariantMap> Component::licenses() const {
    QHash<QString, QVariantMap> result;
    for (const PackageInfo::License &license : std::as_const(d->info.licenses)) {
        QVariantMap map;
        map.insert(QStringLiteral("file"), license.file);
        QString error;
        map.insert(QStringLiteral("content"),
                   QString::fromUtf8(PackageManagerCorePrivate::get(d->core)->metaFile(name(), license.file, &error)));
        result.insert(license.name, map);
    }
    return result;
}

/*!
    Returns \c true if the component is virtual: hidden from the user and installed only when another component
    needs it. Otherwise returns \c false.
*/
bool Component::isVirtual() const { return isTrue(d->info.values.value(QStringLiteral("Virtual"))); }

/*!
    Returns \c true if \c{<Default>} of the package is \c true; otherwise returns \c false.
*/
bool Component::isDefault() const { return isTrue(d->info.values.value(QStringLiteral("Default"))); }

/*!
    Returns \c true if the component is installed; otherwise returns \c false.
*/
bool Component::isInstalled() const { return d->installed; }

/*!
    Returns \c true if the component is chosen: to be installed, or to stay installed. Otherwise returns \c false.

    \sa QInstaller::PackageManagerCore::selectComponent(), QInstaller::PackageManagerCore::deselectComponent()
*/
bool Component::isSelected() const { return d->selected; }

/*!
    Returns \c false if \c{<Checkable>} of the package is \c false; otherwise returns \c true.
*/
bool Component::isCheckable() const {
    return d->info.values.value(QStringLiteral("Checkable"), QStringLiteral("true")).trimmed().toLower() !=
           QLatin1String("false");
}

/*!
    Returns \c true if the component can be selected and deselected; otherwise returns \c false.

    \sa setEnabled()
*/
bool Component::isEnabled() const { return d->enabled; }

/*!
    Lets the component be selected and deselected if \a enabled is \c true, and keeps it as it is otherwise.
*/
void Component::setEnabled(bool enabled) { d->enabled = enabled; }

/*!
    Returns \c true if the component is always installed, \c{<ForcedInstallation>}; otherwise returns \c false.
*/
bool Component::forcedInstallation() const {
    return isTrue(d->info.values.value(QStringLiteral("ForcedInstallation")));
}

/*!
    Returns \c true if the component is marked \c{<Essential>}; otherwise returns \c false.
*/
bool Component::isEssential() const { return isTrue(d->info.values.value(QStringLiteral("Essential"))); }

/*!
    Returns \c true if the component has automatic dependencies and each of them is installed or named in
    \a componentsToInstall; otherwise returns \c false.

    \sa autoDependencies()
*/
bool Component::isAutoDependOn(const QStringList &componentsToInstall) const {
    const QStringList needed = autoDependencies();
    if (needed.isEmpty())
        return false;
    return std::all_of(needed.begin(), needed.end(), [&](const QString &name) {
        const Component *other = d->core->componentByName(name);
        return componentsToInstall.contains(name) || (other != nullptr && other->isInstalled());
    });
}

/*!
    Returns \c true if the component is selected and not installed; otherwise returns \c false.
*/
bool Component::installationRequested() const { return d->selected && !d->installed; }

/*!
    Returns \c true if the component is installed and no longer selected; otherwise returns \c false.
*/
bool Component::uninstallationRequested() const { return d->installed && !d->selected; }

/*!
    Adds the operation called \a operation with the arguments \a parameters to the component. Returns \c true if
    there is an operation of that name; otherwise returns \c false. Variables such as \c{@TargetDir@} in the
    arguments are replaced when the operation is performed.

    \sa QInstaller::Operation::registeredOperations(), createOperations()
*/
bool Component::addOperation(const QString &operation, const QStringList &parameters) {
    Operation *made = Operation::create(operation, d->core);
    if (made == nullptr)
        return false;
    made->setArguments(parameters);
    addOperation(made);
    return true;
}

/*!
    \overload

    Adds the operation called \a operation with the arguments \a parameter1 to \a parameter10, of which those
    that are left out at the end do not count. This is the form that component scripts use:

    \code
    component->addOperation("Copy", "@TargetDir@/README.txt", "@HomeDir@/README.txt");
    \endcode

    The parameters \a parameter2, \a parameter3, \a parameter4, \a parameter5, \a parameter6, \a parameter7,
    \a parameter8 and \a parameter9 are the arguments in between.
*/
bool Component::addOperation(const QString &operation, const QString &parameter1, const QString &parameter2,
                             const QString &parameter3, const QString &parameter4, const QString &parameter5,
                             const QString &parameter6, const QString &parameter7, const QString &parameter8,
                             const QString &parameter9, const QString &parameter10) {
    return addOperation(operation, parameters({parameter1, parameter2, parameter3, parameter4, parameter5, parameter6,
                                               parameter7, parameter8, parameter9, parameter10}));
}

/*!
    Adds the operation called \a operation with the arguments \a parameters, to be performed with administrator
    rights. Returns \c true if there is an operation of that name; otherwise returns \c false.
*/
bool Component::addElevatedOperation(const QString &operation, const QStringList &parameters) {
    if (!addOperation(operation, parameters))
        return false;
    d->operations.last()->setValue(QStringLiteral("admin"), QStringLiteral("true"));
    return true;
}

/*!
    \overload

    Adds the elevated operation called \a operation with the arguments \a parameter1 to \a parameter10; see
    addOperation(). The parameters \a parameter2, \a parameter3, \a parameter4, \a parameter5, \a parameter6,
    \a parameter7, \a parameter8 and \a parameter9 are the arguments in between.
*/
bool Component::addElevatedOperation(const QString &operation, const QString &parameter1, const QString &parameter2,
                                     const QString &parameter3, const QString &parameter4, const QString &parameter5,
                                     const QString &parameter6, const QString &parameter7, const QString &parameter8,
                                     const QString &parameter9, const QString &parameter10) {
    return addElevatedOperation(operation, parameters({parameter1, parameter2, parameter3, parameter4, parameter5,
                                                       parameter6, parameter7, parameter8, parameter9, parameter10}));
}

/*!
    \overload

    Adds \a operation to the component, which takes ownership of it.
*/
void Component::addOperation(Operation *operation) {
    operation->setValue(QStringLiteral("component"), name());
    d->operations.append(operation);
}

/*!
    Returns the operations of the component, in the order in which they are performed. Calls createOperations()
    first if that has not happened yet.
*/
QList<Operation *> Component::operations() const {
    if (!d->operationsCreated)
        const_cast<Component *>(this)->createOperations();
    return d->operations;
}

/*!
    Returns \c true if createOperations() has run; otherwise returns \c false.
*/
bool Component::operationsCreated() const { return d->operationsCreated; }

/*!
    Makes the operations that install the component: createOperationsForArchive() for each of archives(), a
    \c License operation if the component has licenses, the operations of \c{<Operations>} in the package, and one
    for each path given to registerPathForUninstallation(). A subclass that reimplements this calls the base
    class first.
*/
void Component::createOperations() {
    d->operationsCreated = true;
    const QStringList all = archives();
    for (const QString &archive : all)
        createOperationsForArchive(archive);
    if (!d->info.licenses.isEmpty()) {
        QStringList files;
        for (const PackageInfo::License &license : std::as_const(d->info.licenses))
            files.append(license.file);
        addOperation(QStringLiteral("License"), files);
    }
    for (const PackageInfo::OperationSpec &spec : std::as_const(d->info.operations)) {
        if (!addOperation(spec.name, spec.arguments)) {
            // kept, so that installing reports the unknown name instead of leaving the step out
            d->info.values.insert(QStringLiteral("NtUnknownOperation"), spec.name);
        }
    }
    for (const ComponentPrivate::PathToRemove &path : std::as_const(d->pathsToRemove)) {
        addOperation(QStringLiteral("NtRemovePathOnUninstall"),
                     path.wipe ? QStringList{path.path, QStringLiteral("wipe")} : QStringList{path.path});
    }
}

/*!
    Makes the operation that installs \a archive: an \c Extract into \c{@TargetDir@}.
*/
void Component::createOperationsForArchive(const QString &archive) {
    addOperation(QStringLiteral("Extract"), QStringList{archive, QStringLiteral("@TargetDir@")});
}

/*!
    Has \a path removed when the component is uninstalled: a file, or a directory if it is empty by then. With
    \a wipe a directory is removed with everything in it. Call this before the operations are created.
*/
void Component::registerPathForUninstallation(const QString &path, bool wipe) { d->pathsToRemove.append({path, wipe}); }

/*!
    \fn void QInstaller::Component::loaded()

    This signal is emitted when the component has been read and added to its package manager.
*/

/*!
    \fn void QInstaller::Component::valueChanged(const QString &key, const QString &value)

    This signal is emitted when setValue() changes the value of \a key to \a value.
*/

/*!
    \fn void QInstaller::Component::selectedChanged(bool selected)

    This signal is emitted when the component is selected or deselected; \a selected is the new state.
*/

} // namespace QInstaller

#include "moc_component.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
