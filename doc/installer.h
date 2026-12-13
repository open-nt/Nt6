// MIT License - see LICENSE
//
// Overview page about Nt Installer for the NDoc documentation. This file holds only a documentation comment and is not
// part of the library.

/*!
    \page nt-installer.html
    \title Using Nt Installer
    \ingroup guides
    \brief Making installers with the tools and classes of the Qt Installer Framework.

    Nt Installer follows the Qt Installer Framework: a configuration file and a directory of packages become one
    program that installs them, and the installation keeps a maintenance tool that lists and removes what was
    installed. The configuration file, the packages, the operations and the command lines are those of Qt, so a
    project that builds with \c binarycreator builds with \c ntbinarycreator.

    This is the first stage: offline installers on Linux, driven from the command line. See
    \l{What is missing} for the rest.

    \section1 A project

    \code
    config/config.xml
    packages/com.vendor.product/meta/package.xml
    packages/com.vendor.product/meta/license.txt
    packages/com.vendor.product/data/bin/product
    packages/com.vendor.product/data/README.txt
    \endcode

    \c config.xml names the product and where it goes:

    \code
    <Installer>
        <Name>Product</Name>
        <Version>1.0.0</Version>
        <Title>Product Installer</Title>
        <Publisher>Vendor</Publisher>
        <TargetDir>@HomeDir@/product</TargetDir>
    </Installer>
    \endcode

    Each directory below \c packages is a component. Its \c package.xml describes it, and may list operations to
    perform besides unpacking the data:

    \code
    <Package>
        <DisplayName>Product</DisplayName>
        <Description>The program.</Description>
        <Version>1.0.0</Version>
        <ReleaseDate>2026-12-10</ReleaseDate>
        <Default>true</Default>
        <Licenses>
            <License name="License Agreement" file="license.txt"/>
        </Licenses>
        <Operations>
            <Operation name="CreateLink">
                <Argument>@HomeDir@/bin/product</Argument>
                <Argument>@TargetDir@/bin/product</Argument>
            </Operation>
        </Operations>
    </Package>
    \endcode

    What is in \c data is installed into the target directory as it lies there. The elements that are understood
    are \c DisplayName, \c Description, \c Version, \c ReleaseDate, \c Name, \c Default, \c Virtual,
    \c Dependencies (a name, or a name, a dash and a version with \c{=}, \c{>}, \c{<}, \c{>=} or \c{<=} in front),
    \c AutoDependOn, \c SortingPriority, \c ForcedInstallation, \c Essential, \c Checkable, \c Licenses and
    \c Operations. A component whose name continues the name of another one belongs to it.

    \section1 Making the installer

    \code
    ntbinarycreator -c config/config.xml -p packages product-installer
    \endcode

    \c ntbinarycreator packs each directory of \c data into an archive, the loose files into one called
    \c content, and writes them with the configuration and the meta data behind a copy of \c ntinstallerbase.
    \c{--archive-format} chooses \c tar.xz (the default where liblzma is found), \c tar.gz, \c tar.zst, \c tar or
    \c zip; \c{-i} and \c{-e} take or leave packages by name; \c{-t} names another \c ntinstallerbase.
    \c ntarchivegen makes such an archive by itself, for a \c data directory that holds archives already.

    \section1 Installing

    \code
    ./product-installer install --root /opt/product --accept-licenses --confirm-command
    ./product-installer install com.vendor.product.docs TargetDir=/opt/product
    ./product-installer search
    \endcode

    \c install without names installs the default components. Without \c{--accept-licenses} each license is
    shown and asked about, and without \c{--confirm-command} the installer asks before it starts. If a step
    fails, everything done so far is taken back.

    The target directory then holds the maintenance tool:

    \code
    /opt/product/maintenancetool list
    /opt/product/maintenancetool remove com.vendor.product.docs
    /opt/product/maintenancetool remove
    /opt/product/maintenancetool purge
    \endcode

    \c remove with names removes those components and the ones that depend on them; without names it removes the
    installation: what the installer wrote, and the target directory if nothing else is left in it. \c purge
    removes the directory with everything in it.

    \section1 The wizard

    Started with no command on a desktop, the installer opens a wizard, as Qt's does: the welcome, the target
    directory, the components, the licenses, a summary, the installation and the end. The maintenance tool opens
    the same wizard to remove some components or all of them. Its look is Nt's: a dark pine ground with a list of
    the steps at the left and the \c{<Logo>} of \c config.xml at the top right. A \c{<StyleSheet>} in
    \c config.xml replaces that look; the widgets carry the object names of Qt's (\c TargetDirectoryLineEdit,
    \c ComponentsTreeView, \c AcceptLicenseCheckBox and so on). The wizard is QInstaller::PackageManagerGui, in
    the library Nt Installer GUI (\c{Nt::InstallerGui}).

    Two things are Nt's own. With a \c{<StyleSheet>}, the list of steps takes the text color of the palette, so
    \c{QWidget#StepList \{ color: white; \}} sets it; the steps still ahead are fainter. And a package may have a
    picture, \c icon.png in its \c meta directory: the components page shows it in the tree and, larger, above the
    description of the selected component (\c ComponentIconLabel). A package without one shows its parent's.

    \section1 With CPack

    CPack's \c IFW generator writes the configuration and the packages of the Qt Installer Framework from a CMake
    project's install components; pointed at Nt's tools it makes an Nt installer:

    \code
    set(CPACK_IFW_BINARYCREATOR_EXECUTABLE ${NT_TOOLS}/ntbinarycreator)
    set(CPACK_IFW_INSTALLERBASE_EXECUTABLE ${NT_TOOLS}/ntinstallerbase)
    set(CPACK_IFW_FRAMEWORK_VERSION_FORCED 4.6.1)
    include(CPack)
    include(CPackIFW)
    \endcode

    \c{cpack -G IFW} then writes \c{<name>-<version>-<system>.run}. Nt's own installer is made this way: in a build of
    Nt, \c{cmake --build build --target installer} writes \c{build/nt6-<version>-Linux.run}, which installs Nt
    for one user under \c{~/Nt/<version>}. Each library is a component of its own, sorted into kinds as in Qt's
    installer, and each tool goes with the library it serves (\c ntmoc, \c ntrcc and \c ndoc with Nt Core).
    Groups of components with no group above them become one package each for CPack unless
    \c CPACK_COMPONENTS_GROUPING is \c IGNORE; Nt sets that only for the \c IFW generator, in its
    \c CPACK_PROJECT_CONFIG_FILE, so that its other packages stay as they are.

    \section1 Operations

    \c Copy, \c Move, \c SimpleMoveFile, \c Delete, \c Mkdir, \c Rmdir, \c AppendFile, \c PrependFile, \c Replace,
    \c LineReplace, \c Execute (with \c UNDOEXECUTE, a list of accepted exit codes in braces, \c workingdirectory=
    and \c errormessage=), \c ConsumeOutput, \c Extract, \c CreateLink, \c CopyDirectory, \c Settings, \c License
    and \c MinimumProgress, with the arguments that the Qt Installer Framework documents. Each is undone when its
    component is removed. QInstaller::Operation is the class to derive from for one of your own.

    \section1 From C++

    The engine is the library Nt Installer (\c{Nt::Installer} in CMake, \c{#include <QtInstaller>}), which needs
    Nt Core only:

    \code
    QInstaller::PackageManagerCore core;
    if (!core.load("product-installer"))
        return 1;
    core.setValue("TargetDir", "/opt/product");
    core.selectComponent("com.vendor.product.docs");
    if (!core.runInstaller())
        qWarning() << core.error();
    \endcode

    \section1 The files

    An installer is \c ntinstallerbase, then the data, then a table of the data with a SHA-256 of each part, which
    is checked when the part is read. The archives are plain \c tar or \c zip files. The maintenance tool is the
    same program without data; its data is \c{maintenancetool.dat} beside it, with the record of the operations
    that were performed. \c components.xml lists what is installed, as in Qt.

    \section1 What is missing

    \list
    \li The layout of the installer binary is Nt's own: an installer made by Qt's \c binarycreator is not read, nor
        the other way round.
    \li 7z archives are neither written nor read.
    \li Component and control scripts are not run; \c{<Script>} is ignored.
    \li No repositories: no online installers, no updates, no adding of components by the maintenance tool, no
        \c ntrepogen.
    \li The wizard has no pages of a project's own (\c{<UserInterfaces>}), no start menu page and no run
        programs at the end.
    \li No \c CreateDesktopEntry, \c InstallIcons, \c RegisterFileType, \c EnvironmentVariable, \c GlobalConfig or
        \c CreateShortcut, and no gaining of administrator rights: the installer writes where the user may write.
    \li \c ntinstallerbase is linked like any Nt program, so an installer needs on the target machine the shared
        libraries it was built against.
    \li Linux only.
    \endlist

    \sa QInstaller::PackageManagerCore, QInstaller::Component, QInstaller::Operation, QInstaller::Settings
*/
