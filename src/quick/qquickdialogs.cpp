// MIT License - see LICENSE
#include "qquickdialogs_p.h"

#include "qquickcontainer_p.h"
#include "qquickpopup_p.h"

#include <QtCore/qdebug.h>
#include <QtCore/qdir.h>
#include <QtCore/qfileinfo.h>
#include <QtCore/qregularexpression.h>
#include <QtGui/qfontdatabase.h>
#include <QtQml/qqml.h>
#include <QtQml/qqmlcomponent.h>
#include <QtQml/qqmlcontext.h>
#include <QtQml/qqmlengine.h>
#include <QtQuick/qquickitem.h>
#include <QtQuick/qquickwindow.h>

#include <algorithm>
#include <cmath>

// The embedded user interfaces are in a resource of the library, there only once something asks for them.
static void initDialogResources() { Q_INIT_RESOURCE(ntquickdialogs); }

namespace {

void ensureDialogResources() {
    static const bool done = [] {
        initDialogResources();
        return true;
    }();
    (void)done;
}

} // namespace

// QQuickAbstractDialog

QQuickAbstractDialog::QQuickAbstractDialog(QObject *parent) : QObject(parent) {}

QQuickAbstractDialog::~QQuickAbstractDialog() { delete m_impl.data(); }

void QQuickAbstractDialog::setParentWindow(QWindow *window) {
    if (m_parentWindow == window)
        return;
    m_parentWindow = window;
    if (auto *popup = qobject_cast<QQuickPopup *>(m_impl.data()))
        popup->setParentItem(resolveParentItem());
    emit parentWindowChanged();
}

void QQuickAbstractDialog::setTitle(const QString &title) {
    if (m_title == title)
        return;
    m_title = title;
    emit titleChanged();
}

void QQuickAbstractDialog::setFlags(int flags) {
    if (m_flags == flags)
        return;
    m_flags = flags;
    emit flagsChanged();
}

void QQuickAbstractDialog::setModality(int modality) {
    if (m_modality == modality)
        return;
    m_modality = modality;
    emit modalityChanged();
}

void QQuickAbstractDialog::setVisible(bool visible) {
    if (visible)
        open();
    else
        close();
}

void QQuickAbstractDialog::setResult(int result) {
    if (m_result == result)
        return;
    m_result = result;
    emit resultChanged();
}

void QQuickAbstractDialog::componentComplete() {
    m_complete = true;
    if (m_pendingOpen) {
        m_pendingOpen = false;
        open();
    }
}

QQuickItem *QQuickAbstractDialog::resolveParentItem() const {
    if (auto *window = qobject_cast<QQuickWindow *>(m_parentWindow.data()))
        return window->contentItem();
    for (QObject *object = parent(); object; object = object->parent()) {
        if (auto *item = qobject_cast<QQuickItem *>(object))
            return item->window() ? item->window()->contentItem() : item;
        if (auto *window = qobject_cast<QQuickWindow *>(object))
            return window->contentItem();
    }
    return nullptr;
}

bool QQuickAbstractDialog::ensureImplementation() {
    if (m_impl)
        return true;
    QQmlEngine *engine = qmlEngine(this);
    if (!engine) {
        qWarning().noquote() << implementationName() << QStringLiteral("cannot open: it was not made by a QML engine");
        return false;
    }
    ensureDialogResources();
    const QUrl url(QStringLiteral("qrc:/nt/quickdialogs/") + implementationName() + QStringLiteral("Impl.qml"));
    QQmlComponent component(engine, url);
    QObject *impl = component.isReady()
                        ? component.createWithInitialProperties(
                              {{QStringLiteral("dialog"), QVariant::fromValue<QObject *>(this)}}, engine->rootContext())
                        : nullptr;
    auto *popup = qobject_cast<QQuickPopup *>(impl);
    if (!popup) {
        qWarning().noquote() << url.toString() << component.errorString();
        delete impl;
        return false;
    }
    QQmlEngine::setObjectOwnership(popup, QQmlEngine::CppOwnership);
    popup->setParent(this);
    popup->setParentItem(resolveParentItem());
    // A popup that closes by itself, through its close policy, closes the dialog.
    connect(popup, &QQuickPopup::closed, this, [this] { hideImplementation(); });
    m_impl = popup;
    return true;
}

void QQuickAbstractDialog::hideImplementation() {
    if (!m_visible || m_closing)
        return;
    m_visible = false;
    emit visibleChanged();
}

void QQuickAbstractDialog::open() {
    if (!m_complete) {
        m_pendingOpen = true;
        return;
    }
    if (m_visible || !ensureImplementation())
        return;
    aboutToShow();
    if (auto *popup = qobject_cast<QQuickPopup *>(m_impl.data())) {
        if (!popup->parentItem())
            popup->setParentItem(resolveParentItem());
        popup->setModal(m_modality != 0);
        popup->open();
    }
    m_visible = true;
    emit visibleChanged();
}

void QQuickAbstractDialog::close() {
    m_pendingOpen = false;
    if (!m_visible)
        return;
    m_closing = true;
    if (auto *popup = qobject_cast<QQuickPopup *>(m_impl.data()))
        popup->close();
    m_closing = false;
    m_visible = false;
    emit visibleChanged();
}

void QQuickAbstractDialog::accept() { done(Accepted); }

void QQuickAbstractDialog::reject() { done(Rejected); }

void QQuickAbstractDialog::done(int result) {
    close();
    setResult(result);
    if (result == Accepted)
        emit accepted();
    else if (result == Rejected)
        emit rejected();
}

// QQuickMessageDialog

QQuickMessageDialog::QQuickMessageDialog(QObject *parent) : QQuickAbstractDialog(parent) {}

void QQuickMessageDialog::setText(const QString &text) {
    if (m_text == text)
        return;
    m_text = text;
    emit textChanged();
}

void QQuickMessageDialog::setInformativeText(const QString &text) {
    if (m_informativeText == text)
        return;
    m_informativeText = text;
    emit informativeTextChanged();
}

void QQuickMessageDialog::setDetailedText(const QString &text) {
    if (m_detailedText == text)
        return;
    m_detailedText = text;
    emit detailedTextChanged();
}

void QQuickMessageDialog::setButtons(int buttons) {
    if (m_buttons == buttons)
        return;
    m_buttons = buttons;
    emit buttonsChanged();
}

int QQuickMessageDialog::roleOf(int button) {
    switch (button) {
    case Ok:
    case Save:
    case SaveAll:
    case Open:
    case Retry:
    case Ignore:
        return AcceptRole;
    case Cancel:
    case Close:
    case Abort:
        return RejectRole;
    case Discard:
        return DestructiveRole;
    case Help:
        return HelpRole;
    case Apply:
        return ApplyRole;
    case Yes:
    case YesToAll:
        return YesRole;
    case No:
    case NoToAll:
        return NoRole;
    case Reset:
    case RestoreDefaults:
        return ResetRole;
    default:
        return InvalidRole;
    }
}

void QQuickMessageDialog::ntButtonClicked(QObject *box, QObject *button) {
    auto *buttonBox = qobject_cast<QQuickDialogButtonBox *>(box);
    if (!buttonBox || !button)
        return;
    for (int which = Ok; which <= RestoreDefaults; which <<= 1) {
        if ((m_buttons & which) && buttonBox->standardButton(which) == button) {
            ntClickStandardButton(which);
            return;
        }
    }
}

void QQuickMessageDialog::ntClickStandardButton(int button) {
    const int role = roleOf(button);
    emit buttonClicked(button, role);
    switch (role) {
    case AcceptRole:
    case YesRole:
        done(Accepted);
        break;
    case RejectRole:
    case NoRole:
        done(Rejected);
        break;
    case HelpRole:
    case ApplyRole:
    case ResetRole:
        // These leave the dialog open, as in Qt.
        break;
    default:
        done(button);
        break;
    }
}

// QQuickColorDialog

QQuickColorDialog::QQuickColorDialog(QObject *parent) : QQuickAbstractDialog(parent) {}

void QQuickColorDialog::setSelectedColor(const QColor &color) {
    if (m_selected == color)
        return;
    m_selected = color;
    emit selectedColorChanged();
}

void QQuickColorDialog::setOptions(int options) {
    if (m_options == options)
        return;
    m_options = options;
    emit optionsChanged();
}

void QQuickColorDialog::setCurrent(const QColor &color) {
    if (m_current == color)
        return;
    m_current = color;
    emit currentChanged();
}

qreal QQuickColorDialog::ntHue() const {
    const int hue = m_current.hue();
    return hue < 0 ? -1.0 : hue / 360.0;
}

qreal QQuickColorDialog::ntSaturation() const { return m_current.saturation() / 255.0; }

qreal QQuickColorDialog::ntValue() const { return m_current.value() / 255.0; }

qreal QQuickColorDialog::ntAlpha() const { return m_current.alphaF(); }

void QQuickColorDialog::ntSetHsva(qreal h, qreal s, qreal v, qreal a) {
    auto clamp = [](qreal x) { return std::max<qreal>(0.0, std::min<qreal>(1.0, x)); };
    const int hue = static_cast<int>(std::lround(clamp(h) * 359.0));
    QColor color = QColor::fromHsv(hue, static_cast<int>(std::lround(clamp(s) * 255.0)),
                                   static_cast<int>(std::lround(clamp(v) * 255.0)));
    color.setAlphaF((m_options & ShowAlphaChannel) ? clamp(a) : 1.0);
    setCurrent(color);
}

bool QQuickColorDialog::ntSetText(const QString &text) {
    const QString trimmed = text.trimmed();
    if (!QColor::isValidColor(trimmed))
        return false;
    QColor color = QColor::fromString(trimmed);
    if (!(m_options & ShowAlphaChannel))
        color.setAlpha(255);
    setCurrent(color);
    return true;
}

QString QQuickColorDialog::ntText() const {
    return m_current.name((m_options & ShowAlphaChannel) ? QColor::HexArgb : QColor::HexRgb);
}

void QQuickColorDialog::accept() {
    setSelectedColor(m_current);
    QQuickAbstractDialog::accept();
}

// QQuickFontDialog

QQuickFontDialog::QQuickFontDialog(QObject *parent) : QQuickAbstractDialog(parent) {}

void QQuickFontDialog::setSelectedFont(const QFont &font) {
    if (m_selected == font)
        return;
    m_selected = font;
    emit selectedFontChanged();
}

void QQuickFontDialog::setCurrentFont(const QFont &font) {
    if (m_current == font)
        return;
    m_current = font;
    emit currentFontChanged();
}

void QQuickFontDialog::setOptions(int options) {
    if (m_options == options)
        return;
    m_options = options;
    emit optionsChanged();
}

QStringList QQuickFontDialog::families() const {
    QStringList families = QFontDatabase::families();
    families.removeDuplicates();
    std::sort(families.begin(), families.end(),
              [](const QString &a, const QString &b) { return a.compare(b, Qt::CaseInsensitive) < 0; });
    return families;
}

int QQuickFontDialog::ntPointSize() const {
    const int size = m_current.pointSize();
    return size > 0 ? size : 12;
}

void QQuickFontDialog::ntSetFont(const QString &family, int pointSize, bool bold, bool italic) {
    QFont font = m_current;
    if (!family.isEmpty())
        font.setFamily(family);
    if (pointSize > 0)
        font.setPointSize(pointSize);
    font.setBold(bold);
    font.setItalic(italic);
    setCurrentFont(font);
}

void QQuickFontDialog::accept() {
    setSelectedFont(m_current);
    QQuickAbstractDialog::accept();
}

// QQuickFolderBrowsingDialog

QQuickFolderBrowsingDialog::QQuickFolderBrowsingDialog(QObject *parent)
    : QQuickAbstractDialog(parent), m_folder(QUrl::fromLocalFile(QDir::currentPath())) {}

void QQuickFolderBrowsingDialog::setCurrentFolder(const QUrl &folder) {
    if (m_folder == folder)
        return;
    m_folder = folder;
    emit currentFolderChanged();
}

QString QQuickFolderBrowsingDialog::ntFolderPath() const {
    return m_folder.isLocalFile() ? m_folder.toLocalFile() : m_folder.toString();
}

bool QQuickFolderBrowsingDialog::ntSetFolderPath(const QString &path) {
    const QFileInfo info(path);
    if (!info.isDir())
        return false;
    setCurrentFolder(QUrl::fromLocalFile(info.absoluteFilePath()));
    return true;
}

QVariantList QQuickFolderBrowsingDialog::ntEntries(bool foldersOnly, const QStringList &patterns) const {
    QDir dir(ntFolderPath());
    QList<QRegularExpression> filters;
    for (const QString &pattern : patterns) {
        if (pattern != QStringLiteral("*") && !pattern.isEmpty())
            filters.append(QRegularExpression(QRegularExpression::wildcardToRegularExpression(pattern),
                                              QRegularExpression::CaseInsensitiveOption));
    }
    QFileInfoList infos = dir.entryInfoList(QDir::AllEntries | QDir::NoDotAndDotDot);
    std::sort(infos.begin(), infos.end(), [](const QFileInfo &a, const QFileInfo &b) {
        if (a.isDir() != b.isDir())
            return a.isDir();
        return a.fileName().compare(b.fileName(), Qt::CaseInsensitive) < 0;
    });
    QVariantList entries;
    for (const QFileInfo &info : infos) {
        const bool folder = info.isDir();
        if (!folder && foldersOnly)
            continue;
        if (!folder && !filters.isEmpty() &&
            std::none_of(filters.cbegin(), filters.cend(),
                         [&](const QRegularExpression &re) { return re.match(info.fileName()).hasMatch(); }))
            continue;
        QVariantMap entry;
        entry.insert(QStringLiteral("name"), info.fileName());
        entry.insert(QStringLiteral("url"), QUrl::fromLocalFile(info.absoluteFilePath()));
        entry.insert(QStringLiteral("folder"), folder);
        entries.append(entry);
    }
    return entries;
}

void QQuickFolderBrowsingDialog::ntEnter(const QUrl &url) {
    if (url.isLocalFile() && QFileInfo(url.toLocalFile()).isDir())
        setCurrentFolder(url);
}

void QQuickFolderBrowsingDialog::ntUp() {
    QDir dir(ntFolderPath());
    if (dir.cdUp())
        setCurrentFolder(QUrl::fromLocalFile(dir.absolutePath()));
}

// QQuickFileDialog

QQuickFileDialog::QQuickFileDialog(QObject *parent) : QQuickFolderBrowsingDialog(parent) {}

void QQuickFileDialog::setFileMode(int mode) {
    if (m_fileMode == mode)
        return;
    m_fileMode = mode;
    emit fileModeChanged();
}

void QQuickFileDialog::setSelectedFile(const QUrl &file) {
    if (m_selectedFiles.size() == 1 && m_selectedFiles.first() == file)
        return;
    m_selectedFiles = file.isEmpty() ? QList<QUrl>() : QList<QUrl>{file};
    emit selectedFileChanged();
    emit selectedFilesChanged();
}

void QQuickFileDialog::setCurrentFile(const QUrl &file) {
    if (m_currentFiles.size() == 1 && m_currentFiles.first() == file)
        return;
    m_currentFiles = file.isEmpty() ? QList<QUrl>() : QList<QUrl>{file};
    if (file.isLocalFile()) {
        const QFileInfo info(file.toLocalFile());
        if (info.dir().exists())
            setCurrentFolder(QUrl::fromLocalFile(info.absolutePath()));
    }
    emit currentFileChanged();
}

void QQuickFileDialog::setNameFilters(const QStringList &filters) {
    if (m_nameFilters == filters)
        return;
    m_nameFilters = filters;
    emit nameFiltersChanged();
}

void QQuickFileDialog::setFilterIndex(int index) {
    if (m_filterIndex == index)
        return;
    m_filterIndex = index;
    emit filterIndexChanged();
}

void QQuickFileDialog::setDefaultSuffix(const QString &suffix) {
    const QString plain = suffix.startsWith(QLatin1Char('.')) ? suffix.mid(1) : suffix;
    if (m_defaultSuffix == plain)
        return;
    m_defaultSuffix = plain;
    emit defaultSuffixChanged();
}

void QQuickFileDialog::setAcceptLabel(const QString &label) {
    if (m_acceptLabel == label)
        return;
    m_acceptLabel = label;
    emit acceptLabelChanged();
}

void QQuickFileDialog::setRejectLabel(const QString &label) {
    if (m_rejectLabel == label)
        return;
    m_rejectLabel = label;
    emit rejectLabelChanged();
}

void QQuickFileDialog::setOptions(int options) {
    if (m_options == options)
        return;
    m_options = options;
    emit optionsChanged();
}

QStringList QQuickFileDialog::ntPatterns(int index) const {
    const QString filter = m_nameFilters.value(index);
    QString patterns = filter;
    const qsizetype open = filter.lastIndexOf(QLatin1Char('('));
    const qsizetype close = filter.lastIndexOf(QLatin1Char(')'));
    if (open >= 0 && close > open)
        patterns = filter.mid(open + 1, close - open - 1);
    return patterns.split(QLatin1Char(' '), Qt::SkipEmptyParts);
}

QStringList QQuickFileDialog::ntCurrentNames() const {
    QStringList names;
    for (const QUrl &url : m_currentFiles)
        names.append(QFileInfo(url.toLocalFile()).fileName());
    return names;
}

void QQuickFileDialog::ntSetCurrentNames(const QStringList &names) {
    const QDir dir(ntFolderPath());
    QList<QUrl> files;
    for (const QString &name : names) {
        if (!name.trimmed().isEmpty())
            files.append(QUrl::fromLocalFile(dir.absoluteFilePath(name.trimmed())));
    }
    if (m_fileMode != OpenFiles && files.size() > 1)
        files.resize(1);
    if (files == m_currentFiles)
        return;
    m_currentFiles = files;
    emit currentFileChanged();
}

void QQuickFileDialog::aboutToShow() {
    if (!m_selectedFiles.isEmpty() && m_currentFiles.isEmpty()) {
        m_currentFiles = m_selectedFiles;
        emit currentFileChanged();
    }
}

void QQuickFileDialog::accept() {
    QList<QUrl> files;
    for (const QUrl &url : m_currentFiles) {
        QString path = url.toLocalFile();
        const QFileInfo info(path);
        if (m_fileMode == SaveFile) {
            if (!m_defaultSuffix.isEmpty() && info.suffix().isEmpty())
                path += QLatin1Char('.') + m_defaultSuffix;
        } else if (!info.isFile()) {
            continue;
        }
        files.append(QUrl::fromLocalFile(path));
    }
    if (files.isEmpty())
        return; // Nothing chosen yet: the dialog stays open.
    if (files != m_selectedFiles) {
        m_selectedFiles = files;
        emit selectedFileChanged();
        emit selectedFilesChanged();
    }
    QQuickFolderBrowsingDialog::accept();
}

// QQuickFolderDialog

QQuickFolderDialog::QQuickFolderDialog(QObject *parent) : QQuickFolderBrowsingDialog(parent) {}

void QQuickFolderDialog::setSelectedFolder(const QUrl &folder) {
    if (m_selected == folder)
        return;
    m_selected = folder;
    if (folder.isLocalFile() && QFileInfo(folder.toLocalFile()).isDir())
        setCurrentFolder(folder);
    emit selectedFolderChanged();
}

void QQuickFolderDialog::setAcceptLabel(const QString &label) {
    if (m_acceptLabel == label)
        return;
    m_acceptLabel = label;
    emit acceptLabelChanged();
}

void QQuickFolderDialog::setRejectLabel(const QString &label) {
    if (m_rejectLabel == label)
        return;
    m_rejectLabel = label;
    emit rejectLabelChanged();
}

void QQuickFolderDialog::setOptions(int options) {
    if (m_options == options)
        return;
    m_options = options;
    emit optionsChanged();
}

void QQuickFolderDialog::accept() {
    if (m_selected != currentFolder()) {
        m_selected = currentFolder();
        emit selectedFolderChanged();
    }
    QQuickFolderBrowsingDialog::accept();
}

#include "moc_qquickdialogs_p.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
