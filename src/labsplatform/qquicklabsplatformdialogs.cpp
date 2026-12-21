// MIT License - see LICENSE
// The dialogs and StandardPaths of Qt.labs.platform, and the registration of the module. The dialogs are shown by
// QFileDialog, QColorDialog, QFontDialog and QMessageBox of Nt Widgets.
#include "qqmlengine_p.h"
#include "qquicklabsplatform_p.h"

#include <QtCore/qstandardpaths.h>
#include <QtQml/qqml.h>
#include <QtWidgets/qabstractbutton.h>
#include <QtWidgets/qcolordialog.h>
#include <QtWidgets/qfiledialog.h>
#include <QtWidgets/qfontdialog.h>
#include <QtWidgets/qmessagebox.h>

using QtLabsPlatformPrivate::haveWidgets;

// ---- Dialog ----

QQuickLabsPlatformDialog::QQuickLabsPlatformDialog(QObject *parent) : QObject(parent) {}

QQuickLabsPlatformDialog::~QQuickLabsPlatformDialog() = default;

QQmlListProperty<QObject> QQuickLabsPlatformDialog::data() {
    return {this,
            nullptr,
            &QQuickLabsPlatformDialog::appendData,
            &QQuickLabsPlatformDialog::dataCount,
            &QQuickLabsPlatformDialog::dataAt,
            &QQuickLabsPlatformDialog::clearData};
}

void QQuickLabsPlatformDialog::appendData(QQmlListProperty<QObject> *list, QObject *object) {
    if (!object)
        return;
    auto *self = static_cast<QQuickLabsPlatformDialog *>(list->object);
    self->m_data.append(object);
    if (!object->parent())
        object->setParent(self);
}

qsizetype QQuickLabsPlatformDialog::dataCount(QQmlListProperty<QObject> *list) {
    return static_cast<QQuickLabsPlatformDialog *>(list->object)->m_data.size();
}

QObject *QQuickLabsPlatformDialog::dataAt(QQmlListProperty<QObject> *list, qsizetype index) {
    return static_cast<QQuickLabsPlatformDialog *>(list->object)->m_data.value(index);
}

void QQuickLabsPlatformDialog::clearData(QQmlListProperty<QObject> *list) {
    static_cast<QQuickLabsPlatformDialog *>(list->object)->m_data.clear();
}

QWindow *QQuickLabsPlatformDialog::parentWindow() const {
    if (m_parentWindow)
        return m_parentWindow;
    return QtLabsPlatformPrivate::windowOf(parent());
}

void QQuickLabsPlatformDialog::setParentWindow(QWindow *window) {
    if (m_parentWindow == window)
        return;
    m_parentWindow = window;
    emit parentWindowChanged();
}

void QQuickLabsPlatformDialog::setTitle(const QString &title) {
    if (m_title == title)
        return;
    m_title = title;
    if (m_widget)
        m_widget->setWindowTitle(title);
    emit titleChanged();
}

void QQuickLabsPlatformDialog::setFlags(int flags) {
    if (m_flags == flags)
        return;
    m_flags = flags;
    emit flagsChanged();
}

void QQuickLabsPlatformDialog::setModality(int modality) {
    if (m_modality == modality)
        return;
    m_modality = modality;
    emit modalityChanged();
}

void QQuickLabsPlatformDialog::setVisible(bool visible) {
    if (visible)
        open();
    else
        close();
}

void QQuickLabsPlatformDialog::setResult(int result) {
    if (m_result == result)
        return;
    m_result = result;
    emit resultChanged();
}

void QQuickLabsPlatformDialog::componentComplete() {
    m_complete = true;
    if (m_pendingOpen) {
        m_pendingOpen = false;
        open();
    }
}

QDialog *QQuickLabsPlatformDialog::ensureWidget() {
    if (m_widget || !haveWidgets())
        return m_widget.get();
    m_widget.reset(createWidget());
    connect(m_widget.get(), &QDialog::finished, this, [this](int code) {
        if (!m_closing)
            widgetFinished(code);
    });
    return m_widget.get();
}

void QQuickLabsPlatformDialog::open() {
    if (!m_complete) {
        m_pendingOpen = true;
        return;
    }
    if (m_visible)
        return;
    if (QDialog *widget = ensureWidget()) {
        widget->setWindowTitle(m_title);
        widget->setWindowModality(static_cast<Qt::WindowModality>(m_modality));
        syncToWidget(widget);
        widget->open();
        if (QWindow *transientParent = parentWindow()) {
            if (QWindow *handle = widget->windowHandle())
                handle->setTransientParent(transientParent);
        }
    }
    m_visible = true;
    emit visibleChanged();
}

void QQuickLabsPlatformDialog::hideWidget() {
    if (!m_widget || !m_widget->isVisible())
        return;
    m_closing = true;
    m_widget->hide();
    m_closing = false;
}

void QQuickLabsPlatformDialog::close() {
    m_pendingOpen = false;
    hideWidget();
    if (!m_visible)
        return;
    m_visible = false;
    emit visibleChanged();
}

void QQuickLabsPlatformDialog::done(int result) {
    close();
    setResult(result);
}

void QQuickLabsPlatformDialog::accept() {
    if (m_widget)
        acceptWidget(m_widget.get());
    done(Accepted);
    emit accepted();
}

void QQuickLabsPlatformDialog::reject() {
    done(Rejected);
    emit rejected();
}

void QQuickLabsPlatformDialog::widgetFinished(int code) {
    if (code == QDialog::Accepted)
        accept();
    else
        reject();
}

// ---- FileDialog ----

void QQuickLabsPlatformFileNameFilter::setIndex(int index) {
    if (m_index == index)
        return;
    m_index = index;
    emit indexChanged(index);
    update();
}

void QQuickLabsPlatformFileNameFilter::setFilters(const QStringList &filters) {
    m_filters = filters;
    update();
}

void QQuickLabsPlatformFileNameFilter::update() {
    // "Text files (*.txt *.md)" has the name "Text files" and the extensions "txt" and "md".
    const QString filter = m_index >= 0 ? m_filters.value(m_index) : QString();
    QString name = filter;
    QStringList extensions;
    const qsizetype open = filter.indexOf(QLatin1Char('('));
    const qsizetype close = filter.lastIndexOf(QLatin1Char(')'));
    const QString patterns = open >= 0 && close > open ? filter.mid(open + 1, close - open - 1) : filter;
    if (open >= 0 && close > open)
        name = filter.left(open).trimmed();
    for (const QString &pattern : patterns.split(QLatin1Char(' '), Qt::SkipEmptyParts)) {
        const qsizetype dot = pattern.lastIndexOf(QLatin1String("*."));
        if (dot >= 0)
            extensions.append(pattern.mid(dot + 2));
    }
    if (name != m_name) {
        m_name = name;
        emit nameChanged(name);
    }
    if (extensions != m_extensions) {
        m_extensions = extensions;
        emit extensionsChanged(extensions);
    }
}

QQuickLabsPlatformFileDialog::QQuickLabsPlatformFileDialog(QObject *parent)
    : QQuickLabsPlatformDialog(parent), m_filter(new QQuickLabsPlatformFileNameFilter(this)) {}

void QQuickLabsPlatformFileDialog::setFileMode(int mode) {
    if (m_fileMode == mode)
        return;
    m_fileMode = mode;
    emit fileModeChanged();
}

void QQuickLabsPlatformFileDialog::setFile(const QUrl &file) { setFiles(file.isEmpty() ? QList<QUrl>() : QList{file}); }

void QQuickLabsPlatformFileDialog::setFiles(const QList<QUrl> &files) {
    if (m_files == files)
        return;
    const QUrl first = file();
    m_files = files;
    emit filesChanged();
    if (file() != first)
        emit fileChanged();
}

void QQuickLabsPlatformFileDialog::setCurrentFile(const QUrl &file) {
    setCurrentFiles(file.isEmpty() ? QList<QUrl>() : QList{file});
}

void QQuickLabsPlatformFileDialog::setCurrentFiles(const QList<QUrl> &files) {
    if (m_currentFiles == files)
        return;
    const QUrl first = currentFile();
    m_currentFiles = files;
    emit currentFilesChanged();
    if (currentFile() != first)
        emit currentFileChanged();
}

void QQuickLabsPlatformFileDialog::setFolder(const QUrl &folder) {
    if (m_folder == folder)
        return;
    m_folder = folder;
    emit folderChanged();
}

void QQuickLabsPlatformFileDialog::setOptions(int options) {
    if (m_options == options)
        return;
    m_options = options;
    emit optionsChanged();
}

void QQuickLabsPlatformFileDialog::setNameFilters(const QStringList &filters) {
    if (m_filter->filters() == filters)
        return;
    m_filter->setFilters(filters);
    emit nameFiltersChanged();
}

void QQuickLabsPlatformFileDialog::setDefaultSuffix(const QString &suffix) {
    // A leading dot is dropped.
    const QString value = suffix.startsWith(QLatin1Char('.')) ? suffix.mid(1) : suffix;
    if (m_defaultSuffix == value)
        return;
    m_defaultSuffix = value;
    emit defaultSuffixChanged();
}

void QQuickLabsPlatformFileDialog::setAcceptLabel(const QString &label) {
    if (m_acceptLabel == label)
        return;
    m_acceptLabel = label;
    emit acceptLabelChanged();
}

void QQuickLabsPlatformFileDialog::setRejectLabel(const QString &label) {
    if (m_rejectLabel == label)
        return;
    m_rejectLabel = label;
    emit rejectLabelChanged();
}

QDialog *QQuickLabsPlatformFileDialog::createWidget() {
    auto *dialog = new QFileDialog;
    connect(dialog, &QFileDialog::currentChanged, this, [this](const QString &path) {
        setCurrentFile(path.isEmpty() ? QUrl() : QUrl::fromLocalFile(path));
    });
    connect(dialog, &QFileDialog::filterSelected, this, [this](const QString &filter) {
        const qsizetype index = m_filter->filters().indexOf(filter);
        if (index >= 0)
            m_filter->setIndex(int(index));
    });
    return dialog;
}

void QQuickLabsPlatformFileDialog::syncToWidget(QDialog *widget) {
    auto *dialog = static_cast<QFileDialog *>(widget);
    dialog->setAcceptMode(m_fileMode == SaveFile ? QFileDialog::AcceptSave : QFileDialog::AcceptOpen);
    dialog->setFileMode(m_fileMode == OpenFiles  ? QFileDialog::ExistingFiles
                        : m_fileMode == SaveFile ? QFileDialog::AnyFile
                                                 : QFileDialog::ExistingFile);
    dialog->setOptions(QFileDialog::Options(static_cast<QFileDialog::Option>(m_options)));
    if (!m_filter->filters().isEmpty()) {
        // The index is -1 until the dialog first shows a filter: then the first one.
        if (m_filter->index() < 0)
            m_filter->setIndex(0);
        dialog->setNameFilters(m_filter->filters());
        if (m_filter->index() >= 0)
            dialog->selectNameFilter(m_filter->filters().value(m_filter->index()));
    }
    dialog->setDefaultSuffix(m_defaultSuffix);
    if (!m_acceptLabel.isEmpty())
        dialog->setLabelText(QFileDialog::Accept, m_acceptLabel);
    if (!m_rejectLabel.isEmpty())
        dialog->setLabelText(QFileDialog::Reject, m_rejectLabel);
    if (!m_folder.isEmpty())
        dialog->setDirectoryUrl(m_folder);
    if (!currentFile().isEmpty())
        dialog->selectFile(currentFile().isLocalFile() ? currentFile().toLocalFile() : currentFile().toString());
}

void QQuickLabsPlatformFileDialog::acceptWidget(QDialog *widget) {
    auto *dialog = static_cast<QFileDialog *>(widget);
    QList<QUrl> files;
    for (const QString &path : dialog->selectedFiles())
        files.append(QUrl::fromLocalFile(path));
    setCurrentFiles(files);
    setFiles(files);
    setFolder(dialog->directoryUrl());
}

// ---- FolderDialog ----

void QQuickLabsPlatformFolderDialog::setFolder(const QUrl &folder) {
    if (m_folder == folder)
        return;
    m_folder = folder;
    emit folderChanged();
}

void QQuickLabsPlatformFolderDialog::setCurrentFolder(const QUrl &folder) {
    if (m_currentFolder == folder)
        return;
    m_currentFolder = folder;
    emit currentFolderChanged();
}

void QQuickLabsPlatformFolderDialog::setOptions(int options) {
    if (m_options == options)
        return;
    m_options = options;
    emit optionsChanged();
}

void QQuickLabsPlatformFolderDialog::setAcceptLabel(const QString &label) {
    if (m_acceptLabel == label)
        return;
    m_acceptLabel = label;
    emit acceptLabelChanged();
}

void QQuickLabsPlatformFolderDialog::setRejectLabel(const QString &label) {
    if (m_rejectLabel == label)
        return;
    m_rejectLabel = label;
    emit rejectLabelChanged();
}

QDialog *QQuickLabsPlatformFolderDialog::createWidget() {
    auto *dialog = new QFileDialog;
    connect(dialog, &QFileDialog::directoryUrlEntered, this,
            [this](const QUrl &folder) { setCurrentFolder(folder); });
    connect(dialog, &QFileDialog::currentChanged, this, [this](const QString &path) {
        if (!path.isEmpty())
            setCurrentFolder(QUrl::fromLocalFile(path));
    });
    return dialog;
}

void QQuickLabsPlatformFolderDialog::syncToWidget(QDialog *widget) {
    auto *dialog = static_cast<QFileDialog *>(widget);
    dialog->setAcceptMode(QFileDialog::AcceptOpen);
    dialog->setFileMode(QFileDialog::Directory);
    dialog->setOptions(QFileDialog::Options(static_cast<QFileDialog::Option>(m_options)));
    if (!m_acceptLabel.isEmpty())
        dialog->setLabelText(QFileDialog::Accept, m_acceptLabel);
    if (!m_rejectLabel.isEmpty())
        dialog->setLabelText(QFileDialog::Reject, m_rejectLabel);
    const QUrl start = !m_currentFolder.isEmpty() ? m_currentFolder : m_folder;
    if (!start.isEmpty())
        dialog->setDirectoryUrl(start);
}

void QQuickLabsPlatformFolderDialog::acceptWidget(QDialog *widget) {
    auto *dialog = static_cast<QFileDialog *>(widget);
    const QStringList selected = dialog->selectedFiles();
    const QUrl folder = selected.isEmpty() ? dialog->directoryUrl() : QUrl::fromLocalFile(selected.first());
    setCurrentFolder(folder);
    setFolder(folder);
}

// ---- ColorDialog ----

void QQuickLabsPlatformColorDialog::setColor(const QColor &color) {
    if (m_color == color)
        return;
    m_color = color;
    emit colorChanged();
    setCurrentColor(color);
}

void QQuickLabsPlatformColorDialog::setCurrentColor(const QColor &color) {
    if (m_currentColor == color)
        return;
    m_currentColor = color;
    emit currentColorChanged();
}

void QQuickLabsPlatformColorDialog::setOptions(int options) {
    if (m_options == options)
        return;
    m_options = options;
    emit optionsChanged();
}

QDialog *QQuickLabsPlatformColorDialog::createWidget() {
    auto *dialog = new QColorDialog;
    connect(dialog, &QColorDialog::currentColorChanged, this,
            [this](const QColor &color) { setCurrentColor(color); });
    return dialog;
}

void QQuickLabsPlatformColorDialog::syncToWidget(QDialog *widget) {
    auto *dialog = static_cast<QColorDialog *>(widget);
    dialog->setOptions(QColorDialog::ColorDialogOptions(static_cast<QColorDialog::ColorDialogOption>(m_options)));
    dialog->setCurrentColor(m_currentColor.isValid() ? m_currentColor : m_color);
}

void QQuickLabsPlatformColorDialog::acceptWidget(QDialog *widget) {
    setColor(static_cast<QColorDialog *>(widget)->currentColor());
}

// ---- FontDialog ----

void QQuickLabsPlatformFontDialog::setFont(const QFont &font) {
    if (m_font == font)
        return;
    m_font = font;
    emit fontChanged();
    setCurrentFont(font);
}

void QQuickLabsPlatformFontDialog::setCurrentFont(const QFont &font) {
    if (m_currentFont == font)
        return;
    m_currentFont = font;
    emit currentFontChanged();
}

void QQuickLabsPlatformFontDialog::setOptions(int options) {
    if (m_options == options)
        return;
    m_options = options;
    emit optionsChanged();
}

QDialog *QQuickLabsPlatformFontDialog::createWidget() {
    auto *dialog = new QFontDialog;
    connect(dialog, &QFontDialog::currentFontChanged, this, [this](const QFont &font) { setCurrentFont(font); });
    return dialog;
}

void QQuickLabsPlatformFontDialog::syncToWidget(QDialog *widget) {
    auto *dialog = static_cast<QFontDialog *>(widget);
    dialog->setOptions(QFontDialog::FontDialogOptions(static_cast<QFontDialog::FontDialogOption>(m_options)));
    dialog->setCurrentFont(m_currentFont);
}

void QQuickLabsPlatformFontDialog::acceptWidget(QDialog *widget) {
    setFont(static_cast<QFontDialog *>(widget)->currentFont());
}

// ---- MessageDialog ----

void QQuickLabsPlatformMessageDialog::setText(const QString &text) {
    if (m_text == text)
        return;
    m_text = text;
    emit textChanged();
}

void QQuickLabsPlatformMessageDialog::setInformativeText(const QString &text) {
    if (m_informativeText == text)
        return;
    m_informativeText = text;
    emit informativeTextChanged();
}

void QQuickLabsPlatformMessageDialog::setDetailedText(const QString &text) {
    if (m_detailedText == text)
        return;
    m_detailedText = text;
    emit detailedTextChanged();
}

void QQuickLabsPlatformMessageDialog::setButtons(int buttons) {
    if (m_buttons == buttons)
        return;
    m_buttons = buttons;
    emit buttonsChanged();
}

QDialog *QQuickLabsPlatformMessageDialog::createWidget() {
    auto *box = new QMessageBox;
    connect(box, &QMessageBox::buttonClicked, this, [this, box](QAbstractButton *button) {
        const int standard = int(box->standardButton(button));
        if (standard != NoButton)
            buttonClicked(standard);
    });
    return box;
}

void QQuickLabsPlatformMessageDialog::syncToWidget(QDialog *widget) {
    auto *box = static_cast<QMessageBox *>(widget);
    m_answered = false;
    box->setText(m_text);
    box->setInformativeText(m_informativeText);
    box->setDetailedText(m_detailedText);
    // A message box needs a button to close; Qt shows OK when none is chosen.
    box->setStandardButtons(QMessageBox::StandardButtons(static_cast<QMessageBox::StandardButton>(m_buttons == NoButton ? int(Ok) : m_buttons)));
}

void QQuickLabsPlatformMessageDialog::buttonClicked(int button) {
    // As in Qt: the dialog closes first, then reports the button. A button of the accept or yes role accepts, with
    // the result Accepted; one of the reject or no role rejects, with Rejected; the others only close, with the
    // button as the result.
    m_answered = true;
    enum class Role { Accept, Reject, Other };
    Role role = Role::Other;
    switch (button) {
    case Ok:
    case Open:
    case Save:
    case SaveAll:
    case Retry:
    case Ignore:
    case Yes:
    case YesToAll: role = Role::Accept; break;
    case Cancel:
    case Close:
    case Abort:
    case No:
    case NoToAll: role = Role::Reject; break;
    default: break;
    }
    close();
    setResult(role == Role::Accept ? int(Accepted) : role == Role::Reject ? int(Rejected) : button);
    emit clicked(button);
    switch (button) {
    case Ok: emit okClicked(); break;
    case Save: emit saveClicked(); break;
    case SaveAll: emit saveAllClicked(); break;
    case Open: emit openClicked(); break;
    case Yes: emit yesClicked(); break;
    case YesToAll: emit yesToAllClicked(); break;
    case No: emit noClicked(); break;
    case NoToAll: emit noToAllClicked(); break;
    case Abort: emit abortClicked(); break;
    case Retry: emit retryClicked(); break;
    case Ignore: emit ignoreClicked(); break;
    case Close: emit closeClicked(); break;
    case Cancel: emit cancelClicked(); break;
    case Discard: emit discardClicked(); break;
    case Help: emit helpClicked(); break;
    case Apply: emit applyClicked(); break;
    case Reset: emit resetClicked(); break;
    case RestoreDefaults: emit restoreDefaultsClicked(); break;
    default: break;
    }
    if (role == Role::Accept)
        emit accepted();
    else if (role == Role::Reject)
        emit rejected();
}

void QQuickLabsPlatformMessageDialog::widgetFinished(int code) {
    // A box closed without a button, with Escape or by the window manager, rejects.
    Q_UNUSED(code);
    if (!m_answered)
        reject();
}

// ---- StandardPaths ----

namespace {

QList<QUrl> toUrls(const QStringList &paths) {
    QList<QUrl> urls;
    urls.reserve(paths.size());
    for (const QString &path : paths)
        urls.append(QUrl::fromLocalFile(path));
    return urls;
}

QUrl toUrl(const QString &path) { return path.isEmpty() ? QUrl() : QUrl::fromLocalFile(path); }

QStandardPaths::StandardLocation location(int type) { return static_cast<QStandardPaths::StandardLocation>(type); }

} // namespace

QString QQuickLabsPlatformStandardPaths::displayName(int type) const {
    return QStandardPaths::displayName(location(type));
}

QUrl QQuickLabsPlatformStandardPaths::findExecutable(const QString &executableName, const QStringList &paths) const {
    return toUrl(QStandardPaths::findExecutable(executableName, paths));
}

QUrl QQuickLabsPlatformStandardPaths::locate(int type, const QString &fileName, int options) const {
    return toUrl(QStandardPaths::locate(location(type), fileName, QStandardPaths::LocateOptions(static_cast<QStandardPaths::LocateOption>(options))));
}

QList<QUrl> QQuickLabsPlatformStandardPaths::locateAll(int type, const QString &fileName, int options) const {
    return toUrls(QStandardPaths::locateAll(location(type), fileName, QStandardPaths::LocateOptions(static_cast<QStandardPaths::LocateOption>(options))));
}

QList<QUrl> QQuickLabsPlatformStandardPaths::standardLocations(int type) const {
    return toUrls(QStandardPaths::standardLocations(location(type)));
}

QUrl QQuickLabsPlatformStandardPaths::writableLocation(int type) const {
    return toUrl(QStandardPaths::writableLocation(location(type)));
}

void QQuickLabsPlatformStandardPaths::setTestModeEnabled(bool testMode) { QStandardPaths::setTestModeEnabled(testMode); }

// ---- Registration ----

namespace {

struct Installer {
    Installer() {
        QtQmlPrivate::addEngineInitializer([](QtQmlPrivate::EngineData *) {
            static const bool registered = [] {
                const char *uri = "Qt.labs.platform";
                qmlRegisterModule(uri, 1, 1);
                qmlRegisterType<QQuickLabsPlatformMenu>(uri, 1, 0, "Menu");
                qmlRegisterType<QQuickLabsPlatformMenuBar>(uri, 1, 0, "MenuBar");
                qmlRegisterType<QQuickLabsPlatformMenuItem>(uri, 1, 0, "MenuItem");
                qmlRegisterType<QQuickLabsPlatformMenuItemGroup>(uri, 1, 0, "MenuItemGroup");
                qmlRegisterType<QQuickLabsPlatformMenuSeparator>(uri, 1, 0, "MenuSeparator");
                qmlRegisterType<QQuickLabsPlatformSystemTrayIcon>(uri, 1, 0, "SystemTrayIcon");
                qmlRegisterUncreatableType<QQuickLabsPlatformDialog>(uri, 1, 0, "Dialog",
                                                                     QStringLiteral("Dialog is a base type"));
                qmlRegisterType<QQuickLabsPlatformFileDialog>(uri, 1, 0, "FileDialog");
                qmlRegisterType<QQuickLabsPlatformFolderDialog>(uri, 1, 0, "FolderDialog");
                qmlRegisterType<QQuickLabsPlatformColorDialog>(uri, 1, 0, "ColorDialog");
                qmlRegisterType<QQuickLabsPlatformFontDialog>(uri, 1, 0, "FontDialog");
                qmlRegisterType<QQuickLabsPlatformMessageDialog>(uri, 1, 0, "MessageDialog");
                qmlRegisterSingletonType<QQuickLabsPlatformStandardPaths>(
                    uri, 1, 0, "StandardPaths", [](QQmlEngine *, QJSEngine *) -> QObject * {
                        return new QQuickLabsPlatformStandardPaths;
                    });
                return true;
            }();
            (void)registered;
        });
    }
};

const Installer installer;

} // namespace

// The symbol that makes the linker keep this file, and with it the installer, in a static link.
extern "C" int nt_labs_platform_qml_types; // NOLINT(readability-identifier-naming)
int nt_labs_platform_qml_types = 1;        // NOLINT(readability-identifier-naming)

#include "moc_qquicklabsplatform_p.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
