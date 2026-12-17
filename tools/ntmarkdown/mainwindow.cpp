// MIT License - see LICENSE
#include "mainwindow.h"

#include <QtCore/qfileinfo.h>
#include <QtCore/qfile.h>
#include <QtCore/qmimedata.h>
#include <QtCore/qregularexpression.h>
#include <QtCore/qsavefile.h>
#include <QtCore/qsettings.h>
#include <QtCore/qurl.h>
#include <QtGui/qactiongroup.h>
#include <QtGui/qevent.h>
#include <QtGui/qfontdatabase.h>
#include <QtGui/qguiapplication.h>
#include <QtGui/qstylehints.h>
#include <QtGui/qkeysequence.h>
#include <QtGui/qtextdocument.h>
#include <QtGui/qtextformat.h>
#include <QtWidgets/qapplication.h>
#include <QtWidgets/qdockwidget.h>
#include <QtWidgets/qfiledialog.h>
#include <QtWidgets/qmenu.h>
#include <QtWidgets/qmenubar.h>
#include <QtWidgets/qmessagebox.h>
#include <QtWidgets/qplaintextedit.h>
#include <QtWidgets/qscrollbar.h>
#include <QtWidgets/qstackedwidget.h>
#include <QtWidgets/qstatusbar.h>
#include <QtWidgets/qstyle.h>
#include <QtWidgets/qstylefactory.h>
#include <QtWidgets/qtextcursor.h>
#include <QtWidgets/qtabwidget.h>
#include <QtWidgets/qtextbrowser.h>
#include <QtWidgets/qtoolbar.h>
#include <QtWidgets/qtreewidget.h>

#include <algorithm>
#include <cmath>

namespace NtMarkdownApp {

namespace {

const QString GuideUrl = QStringLiteral("qrc:/ntmarkdown/guide/guide.md");

// The names that the View menu shows for the keys of QStyleFactory.
QString themeName(const QString &key) {
    if (key == QStringLiteral("NtAdwaita"))
        return QStringLiteral("Adwaita");
    if (key == QStringLiteral("Material3"))
        return QStringLiteral("Material 3");
    if (key == QStringLiteral("windows11"))
        return QStringLiteral("Fluent");
    return key;
}

QString schemeKey(Qt::ColorScheme scheme) {
    return scheme == Qt::ColorScheme::Light  ? QStringLiteral("light")
           : scheme == Qt::ColorScheme::Dark ? QStringLiteral("dark")
                                             : QStringLiteral("system");
}

Qt::ColorScheme schemeOf(const QString &key) {
    return key == QStringLiteral("light")  ? Qt::ColorScheme::Light
           : key == QStringLiteral("dark") ? Qt::ColorScheme::Dark
                                           : Qt::ColorScheme::Unknown;
}

// A tab: the document as it is drawn, and its source to edit, one of them shown.
class Page : public QStackedWidget {
public:
    Page() {
        view = new QTextBrowser;
        view->setOpenExternalLinks(true);
        editor = new QPlainTextEdit;
        editor->setLineWrapMode(QPlainTextEdit::WidgetWidth);
        addWidget(view);
        addWidget(editor);
    }
    bool editing() const { return currentIndex() == 1; }
    bool modified() const { return editor->document()->isModified(); }

    QTextBrowser *view = nullptr;
    QPlainTextEdit *editor = nullptr;
    QString editorPath; // the file whose source is in the editor
};

Page *pageOf(QWidget *widget) { return dynamic_cast<Page *>(widget); }

// The text of `path`, a file or the guide in the resources.
bool readSource(const QString &path, QString *text) {
    QFile file(path.startsWith(QStringLiteral("qrc:")) ? path.mid(3) : path);
    if (!file.open(QIODevice::ReadOnly))
        return false;
    *text = QString::fromUtf8(file.readAll());
    return true;
}

bool isMarkdown(const QString &path) {
    const QString lower = path.toLower();
    return lower.endsWith(QStringLiteral(".md")) || lower.endsWith(QStringLiteral(".markdown"));
}

} // namespace

MainWindow::MainWindow(QWidget *parent) : QMainWindow(parent) {
    setWindowTitle(QStringLiteral("Markdown Viewer"));
    resize(1100, 800);
    setAcceptDrops(true);
    m_tabs = new QTabWidget(this);
    m_tabs->setTabsClosable(true);
    m_tabs->setMovable(true);
    m_tabs->setDocumentMode(true);
    setCentralWidget(m_tabs);
    connect(m_tabs, &QTabWidget::tabCloseRequested, this, &MainWindow::closeTab);
    connect(m_tabs, &QTabWidget::currentChanged, this, [this](int) { currentChanged(); });

    m_outline = new QTreeWidget;
    m_outline->setHeaderHidden(true);
    m_outlineDock = new QDockWidget(QStringLiteral("Outline"), this);
    m_outlineDock->setObjectName(QStringLiteral("outline"));
    m_outlineDock->setWidget(m_outline);
    addDockWidget(Qt::LeftDockWidgetArea, m_outlineDock);
    connect(m_outline, &QTreeWidget::itemClicked, this, [this](QTreeWidgetItem *item, int) { outlineClicked(item); });

    connect(&m_watcher, &QFileSystemWatcher::fileChanged, this, &MainWindow::fileChanged);
    createActions();
    statusBar()->showMessage(QStringLiteral("Open a Markdown file, or drop one here"));
    currentChanged();
}

void MainWindow::createActions() {
    QMenu *file = menuBar()->addMenu(QStringLiteral("&File"));
    QAction *openAction = file->addAction(QStringLiteral("&Open…"), this, &MainWindow::open);
    openAction->setShortcut(QKeySequence::Open);
    m_reload = file->addAction(QStringLiteral("&Reload"), this, [this] {
        if (QTextBrowser *view = currentView())
            reloadView(view);
    });
    m_reload->setShortcut(QKeySequence::Refresh);
    m_save = file->addAction(QStringLiteral("&Save"), this, [this] { save(); });
    m_save->setShortcut(QKeySequence::Save);
    m_close = file->addAction(QStringLiteral("&Close Tab"), this, [this] { closeTab(m_tabs->currentIndex()); });
    m_close->setShortcut(QKeySequence::Close);
    file->addSeparator();
    QAction *quit = file->addAction(QStringLiteral("&Quit"), this, &QWidget::close);
    quit->setShortcut(QKeySequence::Quit);

    QMenu *go = menuBar()->addMenu(QStringLiteral("&Go"));
    m_back = go->addAction(QStringLiteral("&Back"), this, [this] {
        if (QTextBrowser *view = currentView())
            view->backward();
    });
    m_back->setShortcut(QKeySequence::Back);
    m_forward = go->addAction(QStringLiteral("&Forward"), this, [this] {
        if (QTextBrowser *view = currentView())
            view->forward();
    });
    m_forward->setShortcut(QKeySequence::Forward);

    QMenu *view = menuBar()->addMenu(QStringLiteral("&View"));
    // The source of the document, to edit; the drawn document shows the edits when it comes back.
    m_edit = view->addAction(QStringLiteral("&Edit Source"), this, [this](bool on) { setEditing(on); });
    m_edit->setCheckable(true);
    m_edit->setShortcut(QKeySequence(QStringLiteral("Ctrl+E")));
    view->addSeparator();
    QAction *zoomIn = view->addAction(QStringLiteral("Zoom &In"), this, [this] { zoom(1); });
    zoomIn->setShortcut(QKeySequence::ZoomIn);
    QAction *zoomOut = view->addAction(QStringLiteral("Zoom &Out"), this, [this] { zoom(-1); });
    zoomOut->setShortcut(QKeySequence::ZoomOut);
    view->addAction(QStringLiteral("&Actual Size"), this, [this] { zoom(-m_zoom); });
    view->addSeparator();
    // The look of the window: a style of Nt, and light or dark. Diagrams and tables follow.
    QMenu *theme = view->addMenu(QStringLiteral("&Theme"));
    m_themes = new QActionGroup(this);
    for (const QString &key : QStyleFactory::keys()) {
        QAction *action = theme->addAction(themeName(key), this, [this, key] { setTheme(key); });
        action->setCheckable(true);
        action->setData(key);
        m_themes->addAction(action);
    }
    QMenu *appearance = view->addMenu(QStringLiteral("&Appearance"));
    m_schemes = new QActionGroup(this);
    const std::pair<Qt::ColorScheme, QString> schemes[] = {{Qt::ColorScheme::Unknown, QStringLiteral("&System")},
                                                           {Qt::ColorScheme::Light, QStringLiteral("&Light")},
                                                           {Qt::ColorScheme::Dark, QStringLiteral("&Dark")}};
    for (const auto &entry : schemes) {
        // A structured binding cannot be captured before C++20, which the Android build checks.
        const Qt::ColorScheme scheme = entry.first;
        QAction *action = appearance->addAction(entry.second, this, [this, scheme] { setColorScheme(scheme); });
        action->setCheckable(true);
        action->setData(schemeKey(scheme));
        m_schemes->addAction(action);
    }
    checkAppearance();
    // The desktop may switch between light and dark too.
    connect(QGuiApplication::styleHints(), &QStyleHints::colorSchemeChanged, this, [this] { reloadAll(); });
    view->addSeparator();
    view->addAction(m_outlineDock->toggleViewAction());

    QMenu *help = menuBar()->addMenu(QStringLiteral("&Help"));
    help->addAction(QStringLiteral("Markdown &Guide"), this, &MainWindow::showGuide);
    help->addAction(QStringLiteral("&About Markdown Viewer"), this, &MainWindow::about);

    QToolBar *bar = addToolBar(QStringLiteral("Main"));
    bar->setObjectName(QStringLiteral("main"));
    bar->addAction(openAction);
    bar->addSeparator();
    bar->addAction(m_back);
    bar->addAction(m_forward);
    bar->addAction(m_reload);
    bar->addSeparator();
    bar->addAction(m_edit);
    bar->addAction(m_save);
    bar->addSeparator();
    bar->addAction(zoomOut);
    bar->addAction(zoomIn);
}

bool MainWindow::openFile(const QString &path) {
    const bool guide = path.startsWith(QStringLiteral("qrc:"));
    const QFileInfo info(path);
    const QString absolute = guide ? path : info.absoluteFilePath();
    for (int i = 0; i < m_tabs->count(); ++i) {
        if (pathOf(viewAt(i)) == absolute) {
            m_tabs->setCurrentIndex(i);
            return true;
        }
    }
    if (!guide && (!info.isFile() || !info.isReadable())) {
        statusBar()->showMessage(QStringLiteral("Cannot read %1").arg(path), 5000);
        return false;
    }
    auto *page = new Page;
    QTextBrowser *view = page->view;
    applyZoom(view);
    connect(page->editor, &QPlainTextEdit::modificationChanged, this,
            [this, page](bool) { updateTabText(m_tabs->indexOf(page)); });
    view->setSource(guide ? QUrl(absolute) : QUrl::fromLocalFile(absolute));
    connect(view, &QTextBrowser::sourceChanged, this, [this, view, page](const QUrl &) {
        const int index = m_tabs->indexOf(page);
        if (index >= 0) {
            updateTabText(index);
            m_tabs->setTabToolTip(index, pathOf(view));
        }
        watch();
        if (view == currentView())
            currentChanged();
    });
    connect(view, &QTextBrowser::historyChanged, this, [this, view] {
        if (view == currentView())
            currentChanged();
    });
    connect(view, &QTextBrowser::highlighted, this,
            [this](const QUrl &link) { statusBar()->showMessage(link.isEmpty() ? QString() : link.toString()); });
    const int index = m_tabs->addTab(page, QFileInfo(absolute).fileName());
    m_tabs->setTabToolTip(index, absolute);
    m_tabs->setCurrentIndex(index);
    watch();
    currentChanged();
    return true;
}

void MainWindow::open() {
    const QString start = currentView() && !pathOf(currentView()).startsWith(QStringLiteral("qrc:"))
                              ? QFileInfo(pathOf(currentView())).absolutePath()
                              : QString();
    const QStringList paths = QFileDialog::getOpenFileNames(
        this, QStringLiteral("Open Markdown"), start, QStringLiteral("Markdown (*.md *.markdown);;All files (*)"));
    for (const QString &path : paths)
        openFile(path);
}

void MainWindow::closeTab(int index) {
    QWidget *page = m_tabs->widget(index);
    if (!page || !maybeSave(index))
        return;
    m_tabs->removeTab(index);
    page->deleteLater();
    watch();
    currentChanged();
}

int MainWindow::documentCount() const { return m_tabs->count(); }

QStringList MainWindow::documents() const {
    QStringList paths;
    for (int i = 0; i < m_tabs->count(); ++i)
        paths.append(pathOf(viewAt(i)));
    return paths;
}

QTextBrowser *MainWindow::viewAt(int index) const {
    const Page *page = pageOf(m_tabs->widget(index));
    return page ? page->view : nullptr;
}

QPlainTextEdit *MainWindow::currentEditor() const {
    const Page *page = pageOf(m_tabs->currentWidget());
    return page ? page->editor : nullptr;
}

bool MainWindow::isEditing() const {
    const Page *page = pageOf(m_tabs->currentWidget());
    return page && page->editing();
}

bool MainWindow::isModified(int index) const {
    const Page *page = pageOf(m_tabs->widget(index));
    return page && page->modified();
}

void MainWindow::setEditing(bool editing) {
    Page *page = pageOf(m_tabs->currentWidget());
    if (!page || page->editing() == editing) {
        currentChanged();
        return;
    }
    const QString path = pathOf(page->view);
    if (editing) {
        // The source of the document that is shown, unless the editor has edits of it.
        if (!page->modified() || page->editorPath != path) {
            QString text;
            if (!readSource(path, &text)) {
                statusBar()->showMessage(QStringLiteral("Cannot read %1").arg(path), 5000);
                currentChanged();
                return;
            }
            page->editor->setPlainText(text);
            page->editor->document()->setModified(false);
            page->editorPath = path;
        }
        // The guide is in the program, and cannot be saved.
        page->editor->setReadOnly(path.startsWith(QStringLiteral("qrc:")));
        page->setCurrentIndex(1);
        page->editor->setFocus();
    } else {
        page->setCurrentIndex(0);
        if (page->modified()) {
            // The document with the edits, which are not saved yet; links and pictures are found beside the file.
            const int position = page->view->verticalScrollBar()->value();
            page->view->document()->setBaseUrl(page->view->source());
            page->view->setMarkdown(page->editor->toPlainText());
            page->view->verticalScrollBar()->setValue(position);
        }
        page->view->setFocus();
    }
    currentChanged();
}

bool MainWindow::save() {
    Page *page = pageOf(m_tabs->currentWidget());
    if (!page || page->editorPath.isEmpty() || !page->modified())
        return page != nullptr;
    const QString path = page->editorPath;
    if (path.startsWith(QStringLiteral("qrc:"))) {
        statusBar()->showMessage(QStringLiteral("The guide cannot be saved"), 5000);
        return false;
    }
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(page->editor->toPlainText().toUtf8()) < 0 || !file.commit()) {
        QMessageBox::warning(this, QStringLiteral("Save"), QStringLiteral("Cannot write %1.").arg(path));
        return false;
    }
    page->editor->document()->setModified(false);
    statusBar()->showMessage(QStringLiteral("Saved %1").arg(path), 3000);
    if (pathOf(page->view) == path)
        reloadView(page->view);
    watch(); // a file that is saved by renaming is a new file to watch
    currentChanged();
    return true;
}

bool MainWindow::maybeSave(int index) {
    if (!isModified(index))
        return true;
    m_tabs->setCurrentIndex(index);
    const QMessageBox::StandardButton answer =
        QMessageBox::question(this, QStringLiteral("Unsaved Changes"),
                              QStringLiteral("%1 has changes that are not saved. Save them?")
                                  .arg(QFileInfo(pathOf(viewAt(index))).fileName()),
                              QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel);
    if (answer == QMessageBox::Save)
        return save();
    return answer == QMessageBox::Discard;
}

// The name of the tab's file, with a * while it has edits that are not saved.
void MainWindow::updateTabText(int index) {
    if (index < 0)
        return;
    const QString name = QFileInfo(pathOf(viewAt(index))).fileName();
    m_tabs->setTabText(index, isModified(index) ? name + QStringLiteral(" *") : name);
    if (index == m_tabs->currentIndex())
        currentChanged();
}

QTextBrowser *MainWindow::currentView() const { return viewAt(m_tabs->currentIndex()); }

QString MainWindow::pathOf(const QTextBrowser *view) const {
    if (!view)
        return {};
    const QUrl source = view->source();
    return source.isLocalFile() ? source.toLocalFile() : source.toString();
}

// Watches the files of the tabs, and no others.
void MainWindow::watch() {
    const QStringList watched = m_watcher.files();
    if (!watched.isEmpty())
        m_watcher.removePaths(watched);
    for (const QString &path : documents()) {
        if (!path.startsWith(QStringLiteral("qrc:")) && QFileInfo::exists(path))
            m_watcher.addPath(path);
    }
}

void MainWindow::reloadView(QTextBrowser *view) {
    const int position = view->verticalScrollBar()->value();
    const Page *page = pageOf(view->parentWidget());
    if (page && page->modified() && page->editorPath == pathOf(view))
        view->setMarkdown(page->editor->toPlainText()); // the edits, not the file
    else
        view->reload();
    view->verticalScrollBar()->setValue(position);
    if (view == currentView())
        updateOutline();
}

// A file was changed (an editor that saves by renaming replaces it, so it is watched again).
void MainWindow::fileChanged(const QString &path) {
    for (int i = 0; i < m_tabs->count(); ++i) {
        Page *page = pageOf(m_tabs->widget(i));
        if (pathOf(page->view) != path || !QFileInfo::exists(path))
            continue;
        if (page->modified()) {
            // The edits are kept; saving them replaces what another program wrote.
            statusBar()->showMessage(QStringLiteral("%1 changed on disk; your edits are not saved").arg(path), 8000);
            continue;
        }
        reloadView(page->view);
        if (page->editorPath == path) {
            QString text;
            if (readSource(path, &text) && text != page->editor->toPlainText()) {
                page->editor->setPlainText(text);
                page->editor->document()->setModified(false);
            }
        }
    }
    watch();
}

void MainWindow::currentChanged() {
    QTextBrowser *view = currentView();
    const Page *page = pageOf(m_tabs->currentWidget());
    const bool editing = page && page->editing();
    m_back->setEnabled(view && !editing && view->isBackwardAvailable());
    m_forward->setEnabled(view && !editing && view->isForwardAvailable());
    m_reload->setEnabled(view != nullptr && !(page && page->modified()));
    m_close->setEnabled(view != nullptr);
    m_edit->setEnabled(view != nullptr);
    m_edit->setChecked(editing);
    m_save->setEnabled(page && page->modified());
    const QString path = pathOf(view);
    const QString modified = page && page->modified() ? QStringLiteral(" *") : QString();
    setWindowTitle(view ? QStringLiteral("%1%2 — Markdown Viewer").arg(QFileInfo(path).fileName(), modified)
                        : QStringLiteral("Markdown Viewer"));
    if (view)
        statusBar()->showMessage(path);
    updateOutline();
}

// The headings of the current document, nested by their level.
void MainWindow::updateOutline() {
    m_outline->clear();
    const QTextBrowser *view = currentView();
    if (!view)
        return;
    QList<std::pair<int, QTreeWidgetItem *>> parents;
    for (QTextBlock block = view->document()->begin(); block.isValid(); block = block.next()) {
        const int level = block.blockFormat().headingLevel();
        if (level <= 0 || block.text().trimmed().isEmpty())
            continue;
        while (!parents.isEmpty() && parents.constLast().first >= level)
            parents.removeLast();
        auto *item =
            parents.isEmpty() ? new QTreeWidgetItem(m_outline) : new QTreeWidgetItem(parents.constLast().second);
        item->setText(0, block.text().trimmed());
        item->setData(0, Qt::UserRole, block.blockNumber());
        parents.append({level, item});
    }
    m_outline->expandAll();
}

void MainWindow::outlineClicked(QTreeWidgetItem *item) {
    QTextBrowser *view = currentView();
    if (!view || !item)
        return;
    if (Page *page = pageOf(m_tabs->currentWidget()); page && page->editing()) {
        // The line of the source that makes the heading.
        const QString heading = item->text(0);
        const QRegularExpression atx(QStringLiteral("^ {0,3}#{1,6}\\s+(.*?)\\s*#*\\s*$"));
        QTextBlock line = page->editor->document()->begin();
        for (; line.isValid(); line = line.next()) {
            const QRegularExpressionMatch m = atx.match(line.text());
            if (m.hasMatch() && m.captured(1).contains(heading))
                break;
        }
        if (line.isValid()) {
            QTextCursor cursor = page->editor->textCursor();
            cursor.setPosition(line.position());
            page->editor->setTextCursor(cursor);
            page->editor->ensureCursorVisible();
            page->editor->setFocus();
        }
        return;
    }
    const QTextBlock block = view->document()->findBlockByNumber(item->data(0, Qt::UserRole).toInt());
    if (!block.isValid())
        return;
    const QRectF rect = view->document()->documentLayout()->blockBoundingRect(block);
    view->verticalScrollBar()->setValue(static_cast<int>(std::lround(rect.top())));
}

void MainWindow::applyZoom(QTextBrowser *view) const {
    QFont font = QApplication::font();
    font.setPointSizeF(std::max<qreal>(4, font.pointSizeF() * std::pow(1.15, m_zoom)));
    view->setFont(font);
    view->document()->setDefaultFont(font);
    // The source in a fixed-pitch font of the same size.
    if (const Page *page = pageOf(view->parentWidget())) {
        QFont fixed = QFontDatabase::systemFont(QFontDatabase::FixedFont);
        fixed.setPointSizeF(font.pointSizeF());
        page->editor->setFont(fixed);
    }
}

void MainWindow::zoom(int steps) {
    m_zoom = std::clamp(m_zoom + steps, -6, 10);
    for (int i = 0; i < m_tabs->count(); ++i) {
        QTextBrowser *view = viewAt(i);
        applyZoom(view);
        reloadView(view);
    }
}

void MainWindow::setTheme(const QString &style) {
    if (!QApplication::setStyle(style))
        return;
    QSettings().setValue(QStringLiteral("view/theme"), style);
    checkAppearance();
    reloadAll();
}

void MainWindow::setColorScheme(Qt::ColorScheme scheme) {
    QSettings().setValue(QStringLiteral("view/scheme"), schemeKey(scheme));
    if (scheme == Qt::ColorScheme::Unknown)
        QGuiApplication::styleHints()->unsetColorScheme();
    else
        QGuiApplication::styleHints()->setColorScheme(scheme);
    checkAppearance();
    reloadAll(); // also when the scheme stays what it was, which is cheap
}

void MainWindow::applySavedAppearance() {
    const QSettings settings;
    const QString style = settings.value(QStringLiteral("view/theme")).toString();
    if (!style.isEmpty() && QStyleFactory::keys().contains(style))
        QApplication::setStyle(style);
    const Qt::ColorScheme scheme = schemeOf(settings.value(QStringLiteral("view/scheme")).toString());
    if (scheme != Qt::ColorScheme::Unknown)
        QGuiApplication::styleHints()->setColorScheme(scheme);
}

// Ticks the theme and the color scheme that are in use in the View menu.
void MainWindow::checkAppearance() {
    const QString style = QApplication::style() ? QApplication::style()->name() : QString();
    for (QAction *action : m_themes->actions())
        action->setChecked(action->data().toString().compare(style, Qt::CaseInsensitive) == 0);
    const QString scheme = QSettings().value(QStringLiteral("view/scheme"), QStringLiteral("system")).toString();
    for (QAction *action : m_schemes->actions())
        action->setChecked(action->data().toString() == scheme);
}

// Lays every tab out again: its diagrams and tables are drawn in the colours of the palette.
void MainWindow::reloadAll() {
    for (int i = 0; i < m_tabs->count(); ++i) {
        if (QTextBrowser *view = viewAt(i))
            reloadView(view);
    }
}

void MainWindow::showGuide() { openFile(GuideUrl); }

void MainWindow::about() {
    QMessageBox::about(this, QStringLiteral("About Markdown Viewer"),
                       QStringLiteral("<p><b>Nt Markdown Viewer</b> %1</p>"
                                      "<p>Shows Markdown in tabs, with GitHub's tables, task lists, Mermaid "
                                      "diagrams and mathematics, and Graphviz and Svgbob drawings, through "
                                      "QTextBrowser of Nt.</p>")
                           .arg(QApplication::applicationVersion()));
}

void MainWindow::saveSession() const {
    QSettings settings;
    QStringList files;
    for (const QString &path : documents()) {
        if (!path.startsWith(QStringLiteral("qrc:")))
            files.append(path);
    }
    settings.setValue(QStringLiteral("session/files"), files);
    settings.setValue(QStringLiteral("session/current"), pathOf(currentView()));
    settings.setValue(QStringLiteral("session/zoom"), m_zoom);
    settings.setValue(QStringLiteral("window/geometry"), saveGeometry());
}

bool MainWindow::restoreSession() {
    QSettings settings;
    const QByteArray geometry = settings.value(QStringLiteral("window/geometry")).toByteArray();
    if (!geometry.isEmpty())
        restoreGeometry(geometry);
    m_zoom = std::clamp(settings.value(QStringLiteral("session/zoom"), 0).toInt(), -6, 10);
    const QStringList files = settings.value(QStringLiteral("session/files")).toStringList();
    bool opened = false;
    for (const QString &path : files)
        opened = openFile(path) || opened;
    const QString current = settings.value(QStringLiteral("session/current")).toString();
    for (int i = 0; i < m_tabs->count(); ++i) {
        if (pathOf(viewAt(i)) == current)
            m_tabs->setCurrentIndex(i);
    }
    return opened;
}

void MainWindow::closeEvent(QCloseEvent *event) {
    for (int i = 0; i < m_tabs->count(); ++i) {
        if (!maybeSave(i)) {
            event->ignore();
            return;
        }
    }
    if (m_remember)
        saveSession();
    QMainWindow::closeEvent(event);
}

void MainWindow::dragEnterEvent(QDragEnterEvent *event) {
    const QList<QUrl> urls = event->mimeData() ? event->mimeData()->urls() : QList<QUrl>();
    if (std::any_of(urls.cbegin(), urls.cend(),
                    [](const QUrl &url) { return url.isLocalFile() && isMarkdown(url.toLocalFile()); }))
        event->acceptProposedAction();
}

void MainWindow::dropEvent(QDropEvent *event) {
    const QList<QUrl> urls = event->mimeData() ? event->mimeData()->urls() : QList<QUrl>();
    for (const QUrl &url : urls) {
        if (url.isLocalFile() && isMarkdown(url.toLocalFile()))
            openFile(url.toLocalFile());
    }
    event->acceptProposedAction();
}

} // namespace NtMarkdownApp
