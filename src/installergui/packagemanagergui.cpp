// MIT License - see LICENSE
#include <QtInstallerGui/packagemanagergui.h>

#include "packagemanagercore_p.h"

#include <QtCore/qcoreapplication.h>
#include <QtCore/qdir.h>
#include <QtCore/qhash.h>
#include <QtCore/qfileinfo.h>
#include <QtCore/qlocale.h>
#include <QtCore/qprocess.h>
#include <QtCore/qtimer.h>
#include <QtGui/qbrush.h>
#include <QtGui/qevent.h>
#include <QtGui/qicon.h>
#include <QtGui/qpainter.h>
#include <QtGui/qpixmap.h>
#include <QtInstaller/component.h>
#include <QtWidgets/qboxlayout.h>
#include <QtWidgets/qcheckbox.h>
#include <QtWidgets/qfiledialog.h>
#include <QtWidgets/qlabel.h>
#include <QtWidgets/qlineedit.h>
#include <QtWidgets/qmessagebox.h>
#include <QtWidgets/qplaintextedit.h>
#include <QtWidgets/qprogressbar.h>
#include <QtWidgets/qpushbutton.h>
#include <QtWidgets/qradiobutton.h>
#include <QtWidgets/qtreewidget.h>

#include <algorithm>

namespace QInstaller {

namespace {

// Nt's colors: pine for the ground, neon and teal for what stands on it (see site/index.html).
const QColor kPine(0x0B, 0x2E, 0x27);
const QColor kNight(0x04, 0x12, 0x0F);
const QColor kNeon(0x3F, 0xD9, 0xB4);
const QColor kOnPine(0xE6, 0xF4, 0xF0);
const QColor kLine(0x1E, 0x52, 0x47);

constexpr int kSideWidth = 200;
constexpr int kNameRole = Qt::UserRole + 1;

QString productName(const PackageManagerCore *core) { return core->value(QStringLiteral("ProductName")); }

QString sizeText(qint64 bytes) {
    if (bytes < 1024)
        return QString::number(bytes) + QStringLiteral(" bytes");
    const char *const units[] = {"KB", "MB", "GB", "TB"};
    double value = static_cast<double>(bytes) / 1024.0;
    int unit = 0;
    while (value >= 1024.0 && unit < 3) {
        value /= 1024.0;
        ++unit;
    }
    return QString::number(value, 'f', 2) + QLatin1Char(' ') + QLatin1String(units[unit]);
}

// Joins the lines that a license file breaks at a fixed column into paragraphs, so that the text box wraps them
// at its own width. Blank lines, indented lines and list items keep their line breaks.
QString reflowed(const QString &text) {
    QString result;
    bool open = false; // the last line written takes the next one
    const QStringList lines = QString(text).remove(u'\r').split(u'\n');
    for (const QString &line : lines) {
        const QString trimmed = line.trimmed();
        if (trimmed.isEmpty()) {
            result += open ? QStringLiteral("\n\n") : QStringLiteral("\n");
            open = false;
            continue;
        }
        qsizetype digits = 0;
        while (digits < trimmed.size() && trimmed.at(digits).isDigit())
            ++digits;
        const bool numbered = digits > 0 && digits + 1 < trimmed.size() &&
                              (trimmed.at(digits) == u'.' || trimmed.at(digits) == u')') &&
                              trimmed.at(digits + 1) == u' ';
        const bool listItem =
            numbered || trimmed.startsWith(QStringLiteral("- ")) || trimmed.startsWith(QStringLiteral("* "));
        const bool indented = line.at(0).isSpace();
        if (open && !listItem && !indented) {
            result += u' ' + trimmed;
        } else {
            if (open)
                result += u'\n';
            result += indented ? line : trimmed;
            open = true;
        }
    }
    return result;
}

QLabel *textLabel(const QString &text, QWidget *parent) {
    auto *label = new QLabel(text, parent);
    label->setWordWrap(true);
    label->setAlignment(Qt::AlignLeft | Qt::AlignTop);
    return label;
}

// ---- The list of steps at the side ---------------------------------------------------------------------------------

class StepList : public QWidget {
public:
    StepList(PackageManagerGui *gui, bool themed) : QWidget(gui), m_gui(gui), m_themed(themed) {
        setFixedWidth(kSideWidth);
        setObjectName(QStringLiteral("StepList"));
    }

protected:
    void paintEvent(QPaintEvent *) override {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        const QList<int> ids = m_gui->pageIds();
        const int current = m_gui->currentId();
        int y = 12;
        bool reached = false;
        for (const int id : ids) {
            const auto *page = qobject_cast<PackageManagerPage *>(m_gui->page(id));
            if (page == nullptr || (page->isSkipped() && id != current))
                continue;
            QFont f = font();
            f.setBold(id == current);
            painter.setFont(f);
            // What lies ahead is in the accent color, what is done and where we are in the text color. Under the
            // installer's own style sheet the colors come from the palette (its "color"), what lies ahead dimmed.
            if (m_themed) {
                painter.setPen(reached ? kNeon : kOnPine);
            } else {
                QColor text = palette().color(QPalette::WindowText);
                if (reached)
                    text.setAlphaF(0.55);
                painter.setPen(text);
            }
            painter.drawText(QRect(20, y, width() - 28, 26), Qt::AlignLeft | Qt::AlignVCenter, page->title());
            if (id == current)
                reached = true;
            y += 30;
        }
    }

private:
    PackageManagerGui *m_gui;
    bool m_themed;
};

// ---- Pages ---------------------------------------------------------------------------------------------------------

class IntroductionPage : public PackageManagerPage {
public:
    explicit IntroductionPage(PackageManagerCore *core) : PackageManagerPage(core) {
        setObjectName(QStringLiteral("IntroductionPage"));
        setTitle(QStringLiteral("Welcome"));
        auto *layout = new QVBoxLayout(this);
        if (core->isInstaller()) {
            const QString title = core->value(QStringLiteral("Title"), productName(core) + QStringLiteral(" Setup"));
            layout->addWidget(textLabel(QStringLiteral("Welcome to the ") + title + QStringLiteral(".\n\n") +
                                            QStringLiteral("This wizard installs ") + productName(core) +
                                            QLatin1Char(' ') + core->value(QStringLiteral("ProductVersion")) +
                                            QStringLiteral(" on your computer."),
                                        this));
        } else {
            layout->addWidget(textLabel(QStringLiteral("Welcome to the maintenance of ") + productName(core) +
                                            QStringLiteral(" in ") + QDir::toNativeSeparators(core->targetDir()) +
                                            QStringLiteral(".\n"),
                                        this));
            m_packageManager = new QRadioButton(QStringLiteral("&Remove components"), this);
            m_packageManager->setObjectName(QStringLiteral("PackageManagerRadioButton"));
            m_uninstaller = new QRadioButton(QStringLiteral("Remove &all components"), this);
            m_uninstaller->setObjectName(QStringLiteral("UninstallerRadioButton"));
            m_uninstaller->setChecked(true);
            layout->addWidget(m_packageManager);
            layout->addWidget(m_uninstaller);
        }
        layout->addStretch(1);
    }

protected:
    void leaving() override {
        if (m_uninstaller == nullptr)
            return;
        if (m_uninstaller->isChecked())
            packageManagerCore()->setUninstaller();
        else
            packageManagerCore()->setPackageManager();
    }

private:
    QRadioButton *m_packageManager = nullptr;
    QRadioButton *m_uninstaller = nullptr;
};

class TargetDirectoryPage : public PackageManagerPage {
public:
    explicit TargetDirectoryPage(PackageManagerCore *core) : PackageManagerPage(core) {
        setObjectName(QStringLiteral("TargetDirectoryPage"));
        setTitle(QStringLiteral("Installation Folder"));
        auto *layout = new QVBoxLayout(this);
        layout->addWidget(textLabel(QStringLiteral("Please specify the directory where ") + productName(core) +
                                        QStringLiteral(" will be installed."),
                                    this));
        auto *row = new QHBoxLayout;
        m_edit = new QLineEdit(this);
        m_edit->setObjectName(QStringLiteral("TargetDirectoryLineEdit"));
        auto *browse = new QPushButton(QStringLiteral("B&rowse..."), this);
        browse->setObjectName(QStringLiteral("BrowseDirectoryButton"));
        row->addWidget(m_edit, 1);
        row->addWidget(browse);
        layout->addLayout(row);
        m_warning = textLabel(QString(), this);
        m_warning->setObjectName(QStringLiteral("WarningLabel"));
        layout->addWidget(m_warning);
        layout->addStretch(1);
        connect(browse, &QPushButton::clicked, this, [this] {
            const QString dir =
                QFileDialog::getExistingDirectory(this, QStringLiteral("Select Installation Folder"), m_edit->text());
            if (!dir.isEmpty())
                m_edit->setText(QDir::toNativeSeparators(dir));
        });
        connect(m_edit, &QLineEdit::textChanged, this, [this] {
            m_warning->setText(problem());
            Q_EMIT completeChanged();
        });
    }

    bool isComplete() const override { return problem().isEmpty(); }

    bool validatePage() override {
        if (!isComplete())
            return false;
        packageManagerCore()->setValue(QStringLiteral("TargetDir"),
                                       QDir::fromNativeSeparators(m_edit->text().trimmed()));
        return PackageManagerPage::validatePage();
    }

protected:
    void entering() override { m_edit->setText(QDir::toNativeSeparators(packageManagerCore()->targetDir())); }

private:
    QString problem() const {
        const PackageManagerCore *core = packageManagerCore();
        const QString dir = QDir::cleanPath(QDir::fromNativeSeparators(m_edit->text().trimmed()));
        if (m_edit->text().trimmed().isEmpty())
            return QStringLiteral("The installation path cannot be empty, please specify a valid directory.");
        if (!QDir::isAbsolutePath(dir))
            return QStringLiteral("The installation path cannot be relative, please specify an absolute path.");
        if (!core->settings().allowSpaceInPath() && dir.contains(QLatin1Char(' ')))
            return QStringLiteral("The installation path must not contain any space.");
        if (!core->settings().allowNonAsciiCharacters() &&
            std::any_of(dir.begin(), dir.end(), [](QChar c) { return c.unicode() > 127; }))
            return QStringLiteral("The installation path must not contain non-ASCII characters.");
        const QFileInfo info(dir);
        if (info.exists() && !info.isDir())
            return QStringLiteral(
                "You have selected an existing file or symlink, please choose a different target for installation.");
        if (QFileInfo::exists(dir + QLatin1Char('/') + core->settings().maintenanceToolName()) ||
            QFileInfo::exists(dir + QStringLiteral("/components.xml")))
            return QStringLiteral("The directory you selected already exists and contains an installation. Choose a "
                                  "different target for installation.");
        return QString();
    }

    QLineEdit *m_edit;
    QLabel *m_warning;
};

class ComponentSelectionPage : public PackageManagerPage {
public:
    explicit ComponentSelectionPage(PackageManagerCore *core) : PackageManagerPage(core) {
        setObjectName(QStringLiteral("ComponentSelectionPage"));
        setTitle(QStringLiteral("Select Components"));
        auto *layout = new QVBoxLayout(this);
        layout->addWidget(textLabel(core->isInstaller()
                                        ? QStringLiteral("Please select the components you want to install.")
                                        : QStringLiteral("Please deselect the components you want to remove."),
                                    this));
        auto *buttons = new QHBoxLayout;
        auto *defaults = new QPushButton(QStringLiteral("Def&ault"), this);
        defaults->setObjectName(QStringLiteral("ResetComponentsButton"));
        auto *all = new QPushButton(QStringLiteral("&Select All"), this);
        all->setObjectName(QStringLiteral("SelectAllComponentsButton"));
        auto *none = new QPushButton(QStringLiteral("&Deselect All"), this);
        none->setObjectName(QStringLiteral("DeselectAllComponentsButton"));
        buttons->addStretch(1);
        buttons->addWidget(defaults);
        buttons->addWidget(all);
        buttons->addWidget(none);
        layout->addLayout(buttons);
        auto *row = new QHBoxLayout;
        m_tree = new QTreeWidget(this);
        m_tree->setObjectName(QStringLiteral("ComponentsTreeView"));
        m_tree->setHeaderHidden(true);
        m_tree->setColumnCount(1);
        m_tree->setIconSize(QSize(kTreeIconSize, kTreeIconSize));
        row->addWidget(m_tree, 3);
        // The details of the current component: its icon (an Nt extension, the file icon.png in the meta data
        // of the package or of a package above it) over its description.
        auto *details = new QWidget(this);
        details->setObjectName(QStringLiteral("ComponentDetailsPanel"));
        auto *detailsLayout = new QVBoxLayout(details);
        detailsLayout->setContentsMargins(0, 0, 0, 0);
        m_icon = new QLabel(details);
        m_icon->setObjectName(QStringLiteral("ComponentIconLabel"));
        m_icon->setAlignment(Qt::AlignCenter);
        m_icon->setFixedHeight(kDetailsIconSize + 16);
        m_icon->hide();
        detailsLayout->addWidget(m_icon);
        m_description = textLabel(QString(), details);
        m_description->setObjectName(QStringLiteral("ComponentDescriptionLabel"));
        m_description->setAlignment(Qt::AlignLeft | Qt::AlignTop);
        m_description->setMinimumWidth(150);
        detailsLayout->addWidget(m_description, 1);
        row->addWidget(details, 2);
        layout->addLayout(row, 1);
        m_size = new QLabel(this);
        m_size->setObjectName(QStringLiteral("ComponentSizeLabel"));
        layout->addWidget(m_size);

        connect(m_tree, &QTreeWidget::itemChanged, this, [this](QTreeWidgetItem *item, int) { changed(item); });
        connect(m_tree, &QTreeWidget::currentItemChanged, this, [this](QTreeWidgetItem *item, QTreeWidgetItem *) {
            Component *component = item ? componentOf(item) : nullptr;
            m_description->setText(component ? component->value(QStringLiteral("Description")) : QString());
            const QPixmap icon = component ? iconOf(component) : QPixmap();
            m_icon->setVisible(!icon.isNull());
            if (!icon.isNull())
                m_icon->setPixmap(icon.scaled(kDetailsIconSize, kDetailsIconSize, Qt::KeepAspectRatio,
                                              Qt::SmoothTransformation));
        });
        connect(defaults, &QPushButton::clicked, this, [this] { setAll(Defaults); });
        connect(all, &QPushButton::clicked, this, [this] { setAll(Everything); });
        connect(none, &QPushButton::clicked, this, [this] { setAll(Nothing); });
    }

    bool isSkipped() const override { return packageManagerCore()->isUninstaller(); }

    bool isComplete() const override {
        // an installer installs something; a maintenance tool changes something
        for (const QTreeWidgetItem *item : m_items) {
            const Component *component = componentOf(item);
            const bool checked = item->checkState(0) != Qt::Unchecked;
            if (packageManagerCore()->isInstaller() ? checked : checked != component->isInstalled())
                return true;
        }
        return false;
    }

    bool validatePage() override {
        apply();
        return PackageManagerPage::validatePage();
    }

protected:
    void entering() override {
        if (!m_items.isEmpty())
            return;
        m_updating = true;
        const QList<Component *> roots = packageManagerCore()->components(PackageManagerCore::Root);
        for (Component *root : roots)
            add(root, nullptr);
        // The tree starts with its first level open and the rest collapsed; a package deeper down can ask to be
        // open with ExpandedByDefault, as in Qt's installers.
        for (QTreeWidgetItem *item : std::as_const(m_items)) {
            if (!item->parent() ||
                componentOf(item)->value(QStringLiteral("ExpandedByDefault")) == QLatin1String("true"))
                item->setExpanded(true);
        }
        m_updating = false;
        for (QTreeWidgetItem *item : std::as_const(m_items)) {
            if (item->childCount() == 0)
                updateParents(item);
        }
        if (m_tree->topLevelItemCount() > 0)
            m_tree->setCurrentItem(m_tree->topLevelItem(0));
        updateSize();
    }

private:
    enum Choice { Defaults, Everything, Nothing };

    Component *componentOf(const QTreeWidgetItem *item) const {
        return packageManagerCore()->componentByName(item->data(0, kNameRole).toString());
    }

    // An item that the user cannot change: always installed, or not there to be added.
    bool fixed(const Component *component) const {
        if (packageManagerCore()->isInstaller())
            return component->forcedInstallation() || component->isEssential() || !component->isCheckable();
        return !component->isInstalled() || component->forcedInstallation() || component->isEssential();
    }

    void add(Component *component, QTreeWidgetItem *parent) {
        if (component->isVirtual())
            return;
        auto *item = parent ? new QTreeWidgetItem(parent) : new QTreeWidgetItem(m_tree);
        item->setText(0, component->displayName());
        item->setData(0, kNameRole, component->name());
        const QPixmap icon = iconOf(component);
        if (!icon.isNull())
            item->setIcon(0, QIcon(icon));
        Qt::ItemFlags flags = Qt::ItemIsSelectable | Qt::ItemIsUserCheckable;
        if (!fixed(component))
            flags |= Qt::ItemIsEnabled;
        item->setFlags(flags);
        item->setCheckState(0, component->isSelected() ? Qt::Checked : Qt::Unchecked);
        m_items.append(item);
        const QList<Component *> children = component->childComponents();
        for (Component *child : children)
            add(child, item);
    }

    void changed(QTreeWidgetItem *item) {
        if (m_updating)
            return;
        m_updating = true;
        // a component takes those that belong to it along, both ways
        const Qt::CheckState state = item->checkState(0);
        if (state != Qt::PartiallyChecked)
            setChildren(item, state);
        m_updating = false;
        updateParents(item);
        updateSize();
        Q_EMIT completeChanged();
    }

    void setChildren(QTreeWidgetItem *item, Qt::CheckState state) {
        for (int i = 0; i < item->childCount(); ++i) {
            QTreeWidgetItem *child = item->child(i);
            if (!fixed(componentOf(child)))
                child->setCheckState(0, state);
            setChildren(child, state);
        }
    }

    void updateParents(QTreeWidgetItem *item) {
        m_updating = true;
        for (QTreeWidgetItem *parent = item->parent(); parent != nullptr; parent = parent->parent()) {
            int checked = 0;
            int partial = 0;
            for (int i = 0; i < parent->childCount(); ++i) {
                checked += parent->child(i)->checkState(0) == Qt::Checked ? 1 : 0;
                partial += parent->child(i)->checkState(0) == Qt::PartiallyChecked ? 1 : 0;
            }
            // the component itself is installed as soon as one that belongs to it is
            if (checked == parent->childCount())
                parent->setCheckState(0, Qt::Checked);
            else if (checked + partial > 0)
                parent->setCheckState(0, Qt::PartiallyChecked);
            else if (parent->checkState(0) == Qt::PartiallyChecked)
                parent->setCheckState(0, Qt::Unchecked);
        }
        m_updating = false;
    }

    void setAll(Choice choice) {
        m_updating = true;
        for (QTreeWidgetItem *item : std::as_const(m_items)) {
            const Component *component = componentOf(item);
            if (fixed(component))
                continue;
            const bool on = choice == Everything ||
                            (choice == Defaults &&
                             (packageManagerCore()->isInstaller() ? component->isDefault() : component->isInstalled()));
            item->setCheckState(0, on ? Qt::Checked : Qt::Unchecked);
        }
        m_updating = false;
        for (QTreeWidgetItem *item : std::as_const(m_items)) {
            if (item->childCount() == 0)
                updateParents(item);
        }
        updateSize();
        Q_EMIT completeChanged();
    }

    void apply() {
        PackageManagerCorePrivate *d = PackageManagerCorePrivate::get(packageManagerCore());
        for (const QTreeWidgetItem *item : std::as_const(m_items)) {
            Component *component = componentOf(item);
            if (!fixed(component))
                d->setSelected(component, item->checkState(0) != Qt::Unchecked);
        }
    }

    void updateSize() {
        if (!packageManagerCore()->isInstaller()) {
            m_size->setText(QString());
            return;
        }
        apply();
        qint64 size = 0;
        if (packageManagerCore()->calculateComponentsToInstall()) {
            const QList<Component *> list = packageManagerCore()->orderedComponentsToInstall();
            for (const Component *component : list)
                size += component->value(QStringLiteral("UncompressedSize")).toLongLong();
        }
        m_size->setText(QStringLiteral("This component will occupy approximately ") + sizeText(size) +
                        QStringLiteral(" on your hard disk drive."));
    }

    // The icon of a component: icon.png in its meta data, else that of the package above it.
    QPixmap iconOf(Component *component) {
        const auto found = m_icons.constFind(component->name());
        if (found != m_icons.cend())
            return *found;
        QString problem;
        const QByteArray data = PackageManagerCorePrivate::get(packageManagerCore())
                                    ->metaFile(component->name(), QStringLiteral("icon.png"), &problem);
        QPixmap icon;
        if (data.isEmpty() || !icon.loadFromData(data)) {
            if (Component *parent = component->parentComponent())
                icon = iconOf(parent);
        }
        m_icons.insert(component->name(), icon);
        return icon;
    }

    static constexpr int kDetailsIconSize = 112;
    static constexpr int kTreeIconSize = 22;
    QTreeWidget *m_tree;
    QLabel *m_icon;
    QLabel *m_description;
    QLabel *m_size;
    QHash<QString, QPixmap> m_icons;
    QList<QTreeWidgetItem *> m_items;
    bool m_updating = false;
};

class LicenseAgreementPage : public PackageManagerPage {
public:
    explicit LicenseAgreementPage(PackageManagerCore *core) : PackageManagerPage(core) {
        setObjectName(QStringLiteral("LicenseAgreementPage"));
        setTitle(QStringLiteral("License Agreement"));
        auto *layout = new QVBoxLayout(this);
        m_intro = textLabel(QString(), this);
        layout->addWidget(m_intro);
        m_text = new QPlainTextEdit(this);
        m_text->setObjectName(QStringLiteral("LicenseTextBrowser"));
        m_text->setReadOnly(true);
        layout->addWidget(m_text, 1);
        m_accept = new QCheckBox(QStringLiteral("I &accept the licenses."), this);
        m_accept->setObjectName(QStringLiteral("AcceptLicenseCheckBox"));
        layout->addWidget(m_accept);
        connect(m_accept, &QCheckBox::toggled, this, [this] { Q_EMIT completeChanged(); });
    }

    bool isSkipped() const override { return licenses().isEmpty(); }
    bool isComplete() const override { return m_accept->isChecked(); }

protected:
    void entering() override {
        const QList<QPair<QString, QString>> all = licenses();
        QString text;
        for (const auto &license : all) {
            if (all.size() > 1)
                text += license.first + QStringLiteral("\n\n");
            text += reflowed(license.second) + QStringLiteral("\n\n");
        }
        m_text->setPlainText(text.trimmed());
        m_intro->setText(all.size() > 1
                             ? QStringLiteral("Please read the following license agreements. You must accept the terms "
                                              "contained in these agreements before continuing with the installation.")
                             : QStringLiteral("Please read the following license agreement. You must accept the terms "
                                              "contained in this agreement before continuing with the installation."));
        m_accept->setChecked(packageManagerCore()->autoAcceptLicenses());
    }

private:
    QList<QPair<QString, QString>> licenses() const {
        QList<QPair<QString, QString>> result;
        PackageManagerCore *core = packageManagerCore();
        if (!core->isInstaller() || !core->calculateComponentsToInstall())
            return result;
        const QList<Component *> components = core->orderedComponentsToInstall();
        for (const Component *component : components) {
            const QHash<QString, QVariantMap> licenses = component->licenses();
            QStringList names = licenses.keys();
            std::sort(names.begin(), names.end());
            for (const QString &name : std::as_const(names)) {
                const QString content = licenses.value(name).value(QStringLiteral("content")).toString();
                // several components often carry the same license
                if (!std::any_of(result.constBegin(), result.constEnd(),
                                 [&](const QPair<QString, QString> &seen) { return seen.second == content; }))
                    result.append({name, content});
            }
        }
        return result;
    }

    QLabel *m_intro;
    QPlainTextEdit *m_text;
    QCheckBox *m_accept;
};

class ReadyForInstallationPage : public PackageManagerPage {
public:
    explicit ReadyForInstallationPage(PackageManagerCore *core) : PackageManagerPage(core) {
        setObjectName(QStringLiteral("ReadyForInstallationPage"));
        setTitle(core->isInstaller() ? QStringLiteral("Ready to Install") : QStringLiteral("Ready to Uninstall"));
        setCommitPage(true);
        auto *layout = new QVBoxLayout(this);
        m_message = textLabel(QString(), this);
        m_message->setObjectName(QStringLiteral("MessageLabel"));
        layout->addWidget(m_message);
        m_list = new QPlainTextEdit(this);
        m_list->setObjectName(QStringLiteral("TaskDetailsBrowser"));
        m_list->setReadOnly(true);
        layout->addWidget(m_list, 1);
    }

protected:
    void entering() override {
        PackageManagerCore *core = packageManagerCore();
        setButtonText(QWizard::CommitButton, core->isInstaller()     ? QStringLiteral("&Install")
                                             : core->isUninstaller() ? QStringLiteral("U&ninstall")
                                                                     : QStringLiteral("U&pdate"));
        QStringList lines;
        if (core->isInstaller()) {
            qint64 size = 0;
            if (core->calculateComponentsToInstall()) {
                const QList<Component *> components = core->orderedComponentsToInstall();
                for (const Component *component : components) {
                    lines.append(component->displayName());
                    size += component->value(QStringLiteral("UncompressedSize")).toLongLong();
                }
            } else {
                lines.append(core->error());
            }
            m_message->setText(QStringLiteral("Setup is now ready to begin installing ") + productName(core) +
                               QStringLiteral(" on your computer, in ") + QDir::toNativeSeparators(core->targetDir()) +
                               QStringLiteral(". Installation will use ") + sizeText(size) +
                               QStringLiteral(" of disk space."));
            lines.prepend(QStringLiteral("Components to install:"));
        } else if (core->isUninstaller()) {
            m_message->setText(QStringLiteral("Setup is now ready to begin removing ") + productName(core) +
                               QStringLiteral(" from your computer.\nThe program directory ") +
                               QDir::toNativeSeparators(core->targetDir()) +
                               QStringLiteral(" will be removed if nothing else is left in it."));
            const QList<Component *> components = core->components();
            for (const Component *component : components) {
                if (component->isInstalled())
                    lines.append(component->displayName());
            }
            lines.prepend(QStringLiteral("Components to remove:"));
        } else {
            m_message->setText(QStringLiteral("Setup is now ready to begin updating your installation."));
            if (core->calculateComponentsToUninstall()) {
                const QList<Component *> components = core->componentsToUninstall();
                for (const Component *component : components)
                    lines.append(component->displayName());
            } else {
                lines.append(core->error());
            }
            lines.prepend(QStringLiteral("Components to remove:"));
        }
        m_list->setPlainText(lines.join(QLatin1Char('\n')));
    }

private:
    QLabel *m_message;
    QPlainTextEdit *m_list;
};

class PerformInstallationPage : public PackageManagerPage {
public:
    explicit PerformInstallationPage(PackageManagerCore *core) : PackageManagerPage(core) {
        setObjectName(QStringLiteral("PerformInstallationPage"));
        setTitle(core->isInstaller() ? QStringLiteral("Installing") : QStringLiteral("Uninstalling"));
        auto *layout = new QVBoxLayout(this);
        m_bar = new QProgressBar(this);
        m_bar->setObjectName(QStringLiteral("ProgressBar"));
        m_bar->setRange(0, 100);
        layout->addWidget(m_bar);
        m_status = new QLabel(this);
        m_status->setObjectName(QStringLiteral("ProgressLabel"));
        layout->addWidget(m_status);
        m_details = new QPlainTextEdit(this);
        m_details->setObjectName(QStringLiteral("DetailsBrowser"));
        m_details->setReadOnly(true);
        layout->addWidget(m_details, 1);

        connect(core, &PackageManagerCore::titleMessageChanged, this, [this](const QString &title) {
            m_status->setText(title);
            ++m_step;
            m_bar->setValue(m_steps > 0 ? std::min(95, 5 + 90 * (m_step - 1) / m_steps) : 50);
        });
        connect(core, &PackageManagerCore::detailTextChanged, this, [this](const QString &text) {
            m_pending.append(text);
            // the installation runs in this thread: let the window breathe, but not for every file
            if (m_running && ++m_sinceEvents >= 20)
                flush();
        });
    }

    bool isComplete() const override { return m_done; }
    bool isInterruptible() const override { return false; }
    bool isRunning() const { return m_running; }

protected:
    void entering() override {
        if (m_done || m_running)
            return;
        m_running = true;
        wizard()->button(QWizard::CancelButton)->setEnabled(false);
        QTimer::singleShot(0, this, [this] { run(); });
    }

private:
    void flush() {
        m_sinceEvents = 0;
        if (!m_pending.isEmpty()) {
            m_details->appendPlainText(m_pending.join(QLatin1Char('\n')));
            m_pending.clear();
        }
        QCoreApplication::processEvents();
    }

    void run() {
        PackageManagerCore *core = packageManagerCore();
        m_step = 0;
        bool ok = false;
        if (core->isInstaller()) {
            m_steps =
                core->calculateComponentsToInstall() ? static_cast<int>(core->orderedComponentsToInstall().size()) : 0;
            ok = core->runInstaller();
        } else if (core->isUninstaller()) {
            m_status->setText(QStringLiteral("Removing ") + productName(core));
            m_bar->setValue(50);
            flush();
            ok = core->runUninstaller();
        } else {
            m_status->setText(QStringLiteral("Removing components"));
            m_bar->setValue(50);
            flush();
            ok = core->runPackageUpdater();
        }
        m_running = false;
        flush();
        m_bar->setValue(100);
        m_status->setText(ok ? QStringLiteral("Finished.") : core->error());
        m_done = true;
        wizard()->button(QWizard::CancelButton)->setEnabled(true);
        Q_EMIT completeChanged();
        if (ok)
            wizard()->next();
    }

    QProgressBar *m_bar;
    QLabel *m_status;
    QPlainTextEdit *m_details;
    QStringList m_pending;
    int m_steps = 0;
    int m_step = 0;
    int m_sinceEvents = 0;
    bool m_running = false;
    bool m_done = false;
};

class FinishedPage : public PackageManagerPage {
public:
    explicit FinishedPage(PackageManagerCore *core, bool installer) : PackageManagerPage(core), m_installer(installer) {
        setObjectName(QStringLiteral("FinishedPage"));
        setTitle(QStringLiteral("Finished"));
        setFinalPage(true);
        auto *layout = new QVBoxLayout(this);
        m_message = textLabel(QString(), this);
        m_message->setObjectName(QStringLiteral("MessageLabel"));
        layout->addWidget(m_message);
        m_run = new QCheckBox(this);
        m_run->setObjectName(QStringLiteral("RunItCheckBox"));
        m_run->setChecked(true);
        layout->addWidget(m_run);
        layout->addStretch(1);
    }

    // The program to start when the wizard is finished, empty if none.
    QString programToRun() const {
        return m_run->isVisible() && m_run->isChecked()
                   ? packageManagerCore()->replaceVariables(packageManagerCore()->settings().runProgram())
                   : QString();
    }

protected:
    void entering() override {
        PackageManagerCore *core = packageManagerCore();
        const bool ok = core->status() == PackageManagerCore::Success;
        const QString program = core->replaceVariables(core->settings().runProgram());
        m_run->setVisible(ok && m_installer && !program.isEmpty());
        QString description = core->replaceVariables(core->settings().runProgramDescription());
        if (description.isEmpty())
            description = QStringLiteral("Run ") + productName(core) + QStringLiteral(" now.");
        m_run->setText(description);
        if (!ok)
            m_message->setText(QStringLiteral("The ") + productName(core) + QStringLiteral(" Wizard failed.\n\n") +
                               core->error());
        else
            m_message->setText(QStringLiteral("Click Finish to exit the ") + productName(core) +
                               QStringLiteral(" Wizard."));
    }

private:
    QLabel *m_message;
    QCheckBox *m_run;
    bool m_installer;
};

} // namespace

class PackageManagerGuiPrivate {
public:
    PackageManagerCore *core = nullptr;
    StepList *steps = nullptr;
    PerformInstallationPage *perform = nullptr;
    FinishedPage *finished = nullptr;
    QPixmap logo;
    QPixmap background;
    bool themed = true;
};

// ---- PackageManagerPage --------------------------------------------------------------------------------------------

/*!
    \module NtInstallerGui
    \title Nt Installer GUI C++ Classes
    \brief The wizard of an installer and of its maintenance tool.
    \cmaketarget Nt::InstallerGui

    QInstaller::PackageManagerGui is the wizard that leads through an installation: where to install, what, the
    licenses, the installation itself. It sits on a QInstaller::PackageManagerCore of Nt Installer and needs
    Nt Widgets. See \l{Using Nt Installer}.
*/

/*!
    \class QInstaller::PackageManagerPage
    \inmodule NtInstallerGui
    \since 6.3
    \brief The PackageManagerPage class is a page of the wizard of an installer.

    A page knows the package manager it works for and is told when the user comes to it and leaves it: reimplement
    entering() and leaving(), which the page calls from QWizardPage's initializePage(), validatePage() and
    cleanupPage(). A page that has nothing to show for the current choices returns \c true from isSkipped() and
    the wizard passes over it.

    \differences
    The pages of Qt (\c IntroductionPage, \c TargetDirectoryPage, \c ComponentSelectionPage,
    \c LicenseAgreementPage, \c ReadyForInstallationPage, \c PerformInstallationPage, \c FinishedPage) are not
    public classes: PackageManagerGui makes them, and they are reached with PackageManagerGui::pageById() and by
    the object names of their widgets, which are those of Qt. isSkipped() is an addition of Nt. There is no
    \c setColoredTitle(), \c setPixmap() with a watermark, \c settingsButtonRequested() or \c setValidatePageComponent().
    \enddifferences

    \sa QInstaller::PackageManagerGui
*/

/*!
    Constructs a page that works for the package manager \a core.
*/
PackageManagerPage::PackageManagerPage(PackageManagerCore *core) : m_core(core) {}

/*!
    Destroys the page.
*/
PackageManagerPage::~PackageManagerPage() = default;

/*!
    \fn QInstaller::PackageManagerCore *QInstaller::PackageManagerPage::packageManagerCore() const

    Returns the package manager that the page works for.
*/

/*!
    \fn bool QInstaller::PackageManagerPage::isInterruptible() const

    Returns \c true if the wizard may be closed while this page works. The default implementation returns \c false.
*/

/*!
    \fn bool QInstaller::PackageManagerPage::isSkipped() const

    Returns \c true if the wizard is to pass over the page. The default implementation returns \c false.
*/

/*!
    \reimp

    Calls entering() and emits entered().
*/
void PackageManagerPage::initializePage() {
    entering();
    Q_EMIT entered();
}

/*!
    \reimp

    Calls leaving() and emits left(): the user went back.
*/
void PackageManagerPage::cleanupPage() {
    leaving();
    Q_EMIT left();
}

/*!
    \reimp

    Calls leaving(), emits left() and returns \c true: the user went on.
*/
bool PackageManagerPage::validatePage() {
    leaving();
    Q_EMIT left();
    return true;
}

/*!
    Called when the user comes to the page. The default implementation does nothing.
*/
void PackageManagerPage::entering() {}

/*!
    Called when the user leaves the page, forward or back. The default implementation does nothing.
*/
void PackageManagerPage::leaving() {}

/*!
    \fn void QInstaller::PackageManagerPage::entered()

    This signal is emitted when the user has come to the page.
*/

/*!
    \fn void QInstaller::PackageManagerPage::left()

    This signal is emitted when the user has left the page.
*/

// ---- PackageManagerGui ---------------------------------------------------------------------------------------------

/*!
    \class QInstaller::PackageManagerGui
    \inmodule NtInstallerGui
    \since 6.3
    \brief The PackageManagerGui class is the wizard of an installer and of its maintenance tool.

    Give it a package manager that has loaded its data, and show it:

    \code
    QApplication app(argc, argv);
    QInstaller::PackageManagerCore core;
    if (!core.load())
        return 1;
    QInstaller::PackageManagerGui gui(&core);
    gui.show();
    return app.exec();
    \endcode

    For an installer the pages are the introduction, the installation folder, the components, the licenses of
    the chosen components (passed over when there are none), a summary, the installation and the end. For a
    maintenance tool they are the choice between removing components and removing everything, the components,
    a summary, the removal and the end. The numbers of the pages are those of QInstaller::PackageManagerCore::WizardPage. A
    list at the side shows the pages and where the user is.

    The wizard has a look of its own, dark with the accent color of Nt, set as a style sheet;
    defaultStyleSheet() returns it. A \c{<StyleSheet>} in the configuration of the installer replaces it, a
    \c{<Logo>} is shown at the top right (at its own size, up to 240 by 64 pixels), a \c{<Background>} picture covers
    the whole wizard behind the pages (under a style sheet only; give the pages a transparent background to let it
    show), and \c{<WizardDefaultWidth>} and \c{<WizardDefaultHeight>} give the size.
    Under such a style sheet the list of pages takes its colors from the palette, so the style sheet colors it with
    \c{QWidget#StepList \{ color: ... \}}; the pages still ahead are drawn fainter.

    A package may carry a picture of itself: the file \c icon.png in its \c meta directory. The page of the
    components shows it beside the package in the tree and above the description of the current one; a package
    without one shows that of the package above it.

    \differences
    One class makes the pages for both kinds of program; there are no \c InstallerGui and \c MaintenanceGui. The
    installation runs in the thread of the wizard, which handles events between the steps. There are no control
    scripts, no settings dialog, no translations, no \c{<Watermark>}, \c{<Banner>} or \c{<Background>} pictures and
    no pages from \c{.ui} files. The maintenance tool removes components; it does not add or update them. The
    \c icon.png of a package is Nt's own; Qt's installers ignore it.
    \enddifferences

    \sa QInstaller::PackageManagerPage, QInstaller::PackageManagerCore
*/

/*!
    Constructs the wizard for the package manager \a core, which has loaded its data, with the given \a parent.
*/
PackageManagerGui::PackageManagerGui(PackageManagerCore *core, QWidget *parent)
    : QWizard(parent), d(std::make_unique<PackageManagerGuiPrivate>()) {
    d->core = core;
    setObjectName(QStringLiteral("PackageManagerGui"));
    const Settings &settings = core->settings();
    QString title = settings.title();
    if (title.isEmpty())
        title = settings.applicationName() + QStringLiteral(" Setup");
    setWindowTitle(core->isInstaller() ? title : QStringLiteral("Maintain ") + settings.applicationName());
    setOption(QWizard::NoBackButtonOnStartPage);
    setOption(QWizard::NoBackButtonOnLastPage);

    PackageManagerCorePrivate *cd = PackageManagerCorePrivate::get(core);
    const QByteArray sheet = cd->configFile(settings.value(QStringLiteral("StyleSheet")).toString());
    d->themed = sheet.isEmpty();
    if (d->themed) {
        // the views take their ground from the palette
        QPalette dark = palette();
        dark.setColor(QPalette::Window, kNight);
        dark.setColor(QPalette::WindowText, kOnPine);
        dark.setColor(QPalette::Base, QColor(0x07, 0x1F, 0x1A));
        dark.setColor(QPalette::AlternateBase, QColor(0x0B, 0x2E, 0x27));
        dark.setColor(QPalette::Text, kOnPine);
        dark.setColor(QPalette::Button, kPine);
        dark.setColor(QPalette::ButtonText, kOnPine);
        dark.setColor(QPalette::Highlight, QColor(0x13, 0x97, 0x7F));
        dark.setColor(QPalette::HighlightedText, Qt::white);
        dark.setColor(QPalette::PlaceholderText, QColor(0x6F, 0x8F, 0x86));
        dark.setColor(QPalette::Disabled, QPalette::Text, QColor(0x6F, 0x8F, 0x86));
        dark.setColor(QPalette::Disabled, QPalette::WindowText, QColor(0x6F, 0x8F, 0x86));
        dark.setColor(QPalette::Disabled, QPalette::ButtonText, QColor(0x6F, 0x8F, 0x86));
        setPalette(dark);
    }
    setStyleSheet(sheet.isEmpty() ? defaultStyleSheet() : QString::fromUtf8(sheet));
    const QByteArray logo = cd->configFile(settings.value(QStringLiteral("Logo")).toString());
    if (!logo.isEmpty())
        d->logo.loadFromData(logo);
    const QByteArray background = cd->configFile(settings.value(QStringLiteral("Background")).toString());
    if (!background.isEmpty())
        d->background.loadFromData(background);

    const bool installer = core->isInstaller();
    setPage(PackageManagerCore::Introduction, new IntroductionPage(core));
    if (installer)
        setPage(PackageManagerCore::TargetDirectory, new TargetDirectoryPage(core));
    setPage(PackageManagerCore::ComponentSelection, new ComponentSelectionPage(core));
    if (installer)
        setPage(PackageManagerCore::LicenseCheck, new LicenseAgreementPage(core));
    setPage(PackageManagerCore::ReadyForInstallation, new ReadyForInstallationPage(core));
    d->perform = new PerformInstallationPage(core);
    setPage(PackageManagerCore::PerformInstallation, d->perform);
    d->finished = new FinishedPage(core, installer);
    setPage(PackageManagerCore::InstallationFinished, d->finished);

    d->steps = new StepList(this, d->themed);
    setSideWidget(d->steps);
    connect(this, &QWizard::currentIdChanged, this, [this] { d->steps->update(); });
    connect(this, &QDialog::accepted, this, [this] {
        const QString program = d->finished->programToRun();
        if (!program.isEmpty())
            QProcess::startDetached(program, d->core->replaceVariables(d->core->settings().runProgramArguments()));
    });

    resize(settings.value(QStringLiteral("WizardDefaultWidth"), 800).toInt(),
           settings.value(QStringLiteral("WizardDefaultHeight"), 560).toInt());
}

/*!
    Destroys the wizard.
*/
PackageManagerGui::~PackageManagerGui() = default;

/*!
    Returns the package manager that the wizard works for.
*/
PackageManagerCore *PackageManagerGui::packageManagerCore() const { return d->core; }

/*!
    Returns the page with the number \a id, a value of PackageManagerCore::WizardPage, or \c nullptr.
*/
QWidget *PackageManagerGui::pageById(int id) const { return page(id); }

/*!
    Returns the page that is shown, or \c nullptr.
*/
QWidget *PackageManagerGui::currentPageWidget() const { return currentPage(); }

/*!
    Clicks the button \a wizardButton, a value of QWizard::WizardButton, after \a delayInMs milliseconds, or right
    away if that is 0. Does nothing if the button is not enabled then.
*/
void PackageManagerGui::clickButton(int wizardButton, int delayInMs) {
    QAbstractButton *target = button(static_cast<QWizard::WizardButton>(wizardButton));
    if (target == nullptr)
        return;
    const auto click = [target] {
        if (target->isEnabled())
            target->click();
    };
    if (delayInMs <= 0)
        click();
    else
        QTimer::singleShot(delayInMs, target, click);
}

/*!
    Returns \c true if the button \a wizardButton, a value of QWizard::WizardButton, can be clicked; otherwise
    returns \c false.
*/
bool PackageManagerGui::isButtonEnabled(int wizardButton) {
    const QAbstractButton *target = button(static_cast<QWizard::WizardButton>(wizardButton));
    return target != nullptr && target->isEnabled();
}

/*!
    \reimp

    Returns the number of the next page that is not passed over, or -1 after the last one.
*/
int PackageManagerGui::nextId() const {
    const QList<int> ids = pageIds();
    for (qsizetype i = ids.indexOf(currentId()) + 1; i > 0 && i < ids.size(); ++i) {
        const auto *next = qobject_cast<PackageManagerPage *>(page(ids.at(i)));
        if (next == nullptr || !next->isSkipped())
            return ids.at(i);
    }
    return -1;
}

/*!
    \reimp

    Closes the wizard, after asking if an installation has not been done yet. Does nothing while the
    installation runs.
*/
void PackageManagerGui::reject() {
    if (d->perform->isRunning())
        return;
    const bool done =
        d->core->status() == PackageManagerCore::Success || d->core->status() == PackageManagerCore::Failure;
    if (!done && isVisible()) {
        const QString what = d->core->isInstaller() ? QStringLiteral("installer") : QStringLiteral("maintenance");
        if (QMessageBox::question(this, QStringLiteral("Question"),
                                  QStringLiteral("Do you want to cancel the ") + what +
                                      QStringLiteral(" application?")) != QMessageBox::Yes)
            return;
        d->core->setCanceled();
    }
    QWizard::reject();
}

/*!
    Returns the style sheet that gives the wizard its look when the configuration names none: a dark ground,
    light text, and outlined buttons and fields in the accent color.
*/
QString PackageManagerGui::defaultStyleSheet() {
    return QStringLiteral(R"(
QLabel#NtWizardTitle { font-size: 20px; font-weight: normal; color: #FFFFFF; padding: 6px 4px 10px 4px; }
QPushButton { background-color: transparent; color: #E6F4F0; border: 1px solid #3FD9B4; border-radius: 3px;
    padding: 5px 18px; min-width: 64px; }
QPushButton:hover { background-color: #0F3A31; }
QPushButton:pressed { background-color: #13977F; }
QPushButton:default { border: 1px solid #FFFFFF; }
QPushButton:disabled { color: #4A5E58; border: 1px solid #1E5247; }
QLineEdit { background-color: #071F1A; color: #E6F4F0; border: 1px solid #3FD9B4; border-radius: 3px; padding: 5px;
    selection-background-color: #13977F; }
QPlainTextEdit, QTextEdit { background-color: #071F1A; color: #E6F4F0; border: 1px solid #1E5247;
    selection-background-color: #13977F; selection-color: #FFFFFF; }
/* the palette gives the items their colors, and forced ones are grey */
QTreeView { background-color: #071F1A; border: 1px solid #1E5247;
    selection-background-color: #13977F; selection-color: #FFFFFF; }
QCheckBox, QRadioButton, QLabel { color: #E6F4F0; background-color: transparent; }
QProgressBar { background-color: #071F1A; border: 1px solid #1E5247; border-radius: 3px; color: #E6F4F0; }
QProgressBar::chunk { background-color: #3FD9B4; }
)");
}

/*!
    \reimp

    Paints the ground of the wizard, unless a style sheet of the installer does, and the logo of the installer.
*/
void PackageManagerGui::paintEvent(QPaintEvent *event) {
    if (!d->themed) {
        // the style sheet draws the ground, the background picture covers it, the logo goes at the top right
        QWizard::paintEvent(event);
        if (d->logo.isNull() && d->background.isNull())
            return;
        QPainter painter(this);
        if (!d->background.isNull()) {
            const QSize size = d->background.size().scaled(this->size(), Qt::KeepAspectRatioByExpanding);
            painter.setRenderHint(QPainter::SmoothPixmapTransform);
            painter.drawPixmap(QRect(QPoint((width() - size.width()) / 2, (height() - size.height()) / 2), size),
                               d->background);
        }
        if (!d->logo.isNull())
            paintLogo(&painter);
        return;
    }
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    QLinearGradient ground(0, 0, width(), height());
    ground.setColorAt(0.0, kPine);
    ground.setColorAt(0.55, kNight);
    ground.setColorAt(1.0, kNight);
    painter.fillRect(rect(), ground);
    // a glow from the lower left, behind the list of steps
    QRadialGradient glow(QPointF(0, height()), std::max(width(), height()) * 0.7);
    QColor inner = kNeon;
    inner.setAlpha(70);
    QColor outer = kNeon;
    outer.setAlpha(0);
    glow.setColorAt(0.0, inner);
    glow.setColorAt(1.0, outer);
    painter.fillRect(rect(), glow);
    painter.setPen(kLine);
    if (!d->logo.isNull())
        paintLogo(&painter);
}

// At its own size up to 240 by 64 pixels, 20 from the right, its middle level with the title: a 44 pixel high logo
// sits 12 from the top.
void PackageManagerGui::paintLogo(QPainter *painter) {
    QSize size = d->logo.size();
    if (size.width() > 240 || size.height() > 64)
        size = size.scaled(240, 64, Qt::KeepAspectRatio);
    painter->setRenderHint(QPainter::SmoothPixmapTransform);
    painter->drawPixmap(QRect(width() - size.width() - 20, std::max(2, 34 - size.height() / 2), size.width(),
                              size.height()),
                        d->logo);
}

} // namespace QInstaller

#include "moc_packagemanagergui.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
