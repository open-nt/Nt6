// MIT License - see LICENSE
#include "mainwindow.h"

#include "actioneditor_p.h"
#include "formwindow_p.h"
#include "ntwidgets.h"
#include "objectinspector_p.h"
#include "pluginmanager_p.h"
#include "propertyeditor_p.h"
#include "resourcebrowser_p.h"
#include "signalsloteditor_p.h"
#include "templates.h"
#include "widgetbox_p.h"

#include <QtCore/qbuffer.h>
#include <QtCore/qregularexpression.h>
#include <QtDesigner/extension.h>
#include <QtDesigner/qdesignerformeditorinterface.h>
#include <QtCore/qdir.h>
#include <QtCore/qsavefile.h>
#include <QtCore/qstandardpaths.h>
#include <QtCore/qtimer.h>
#include <QtCore/qcoreapplication.h>
#include <QtCore/qfileinfo.h>
#include <QtCore/qsettings.h>
#include <QtGui/qaction.h>
#include <QtGui/qevent.h>
#include <QtGui/qfontdatabase.h>
#include <QtGui/qpainter.h>
#include <QtIcons/qiconfont.h>
#include <QtGui/qundogroup.h>
#include <QtGui/qundostack.h>
#include <QtUiTools/quiloader.h>
#include <QtWidgets/qapplication.h>
#include <QtWidgets/qboxlayout.h>
#include <QtWidgets/qcheckbox.h>
#include <QtWidgets/qcombobox.h>
#include <QtWidgets/qformlayout.h>
#include <QtWidgets/qtabwidget.h>
#include <QtWidgets/qlistwidget.h>
#include <QtWidgets/qfontcombobox.h>
#include <QtWidgets/qgroupbox.h>
#include <QtWidgets/qdialog.h>
#include <QtWidgets/qdialogbuttonbox.h>
#include <QtWidgets/qplaintextedit.h>
#include <QtWidgets/qspinbox.h>
#include <QtWidgets/qdockwidget.h>
#include <QtWidgets/qfiledialog.h>
#include <QtWidgets/qheaderview.h>
#include <QtWidgets/qlabel.h>
#include <QtWidgets/qlineedit.h>
#include <QtWidgets/qmdiarea.h>
#include <QtWidgets/qmdisubwindow.h>
#include <QtWidgets/qmenu.h>
#include <QtWidgets/qmenubar.h>
#include <QtWidgets/qmessagebox.h>
#include <QtWidgets/qpushbutton.h>
#include <QtWidgets/qstatusbar.h>
#include <QtWidgets/qtablewidget.h>
#include <QtWidgets/qtoolbar.h>
#include <QtWidgets/qtoolbutton.h>
#include <QtWidgets/qframe.h>
#include <QtWidgets/qtreewidget.h>

using namespace QtDesignerPrivate;

namespace {

QSettings &settings() {
    static QSettings s(QStringLiteral("Nt"), QStringLiteral("ntdesigner"));
    return s;
}

FormWindow *formOf(QMdiSubWindow *window) { return window ? qobject_cast<FormWindow *>(window->widget()) : nullptr; }

// The dialog at startup: the templates on the left, what they look like on the right.
class NewFormDialog : public QDialog {
public:
    explicit NewFormDialog(DesignerMainWindow *main) : QDialog(main), m_main(main) {
        setWindowTitle(tr("New Form"));
        m_tree = new QTreeWidget(this);
        m_tree->setHeaderHidden(true);
        m_preview = new QLabel(this);
        m_preview->setAlignment(Qt::AlignHCenter | Qt::AlignTop);
        m_preview->setMinimumSize(300, 260);
        auto *forms = new QTreeWidgetItem(m_tree, QStringList{tr("templates/forms")});
        for (const FormTemplate &t : formTemplates()) {
            auto *item = new QTreeWidgetItem(forms, QStringList{t.name});
            item->setData(0, Qt::UserRole, t.contents);
        }
        // The forms found in the template paths of the preferences, one entry for each directory.
        for (const QString &path : settings().value(QStringLiteral("templatePaths")).toStringList()) {
            const QFileInfoList files = QDir(path).entryInfoList({QStringLiteral("*.ui")}, QDir::Files, QDir::Name);
            if (files.isEmpty())
                continue;
            auto *category = new QTreeWidgetItem(m_tree, QStringList{path});
            for (const QFileInfo &fi : files) {
                QFile file(fi.absoluteFilePath());
                if (!file.open(QIODevice::ReadOnly))
                    continue;
                auto *item = new QTreeWidgetItem(category, QStringList{fi.completeBaseName()});
                item->setData(0, Qt::UserRole, QString::fromUtf8(file.readAll()));
            }
            category->setExpanded(true);
        }
        // As in Qt Designer: the classes that hold other widgets, by their class names.
        auto *widgets = new QTreeWidgetItem(m_tree, QStringList{tr("Widgets")});
        const QStringList available = main->widgetBox()->classNames();
        for (const char *name : {"QDockWidget", "QFrame", "QGroupBox", "QScrollArea", "QMdiArea", "QTabWidget",
                                 "QToolBox", "QStackedWidget", "QWizard", "QWizardPage"}) {
            const QString cls = QLatin1String(name);
            if (!available.contains(cls) && !cls.startsWith(QLatin1String("QWizard")))
                continue;
            auto *item = new QTreeWidgetItem(widgets, QStringList{cls});
            item->setData(0, Qt::UserRole, templateForClass(cls));
        }
        forms->setExpanded(true);
        widgets->setExpanded(true);
        m_startup = new QCheckBox(tr("Show this Dialog on Startup"), this);
        m_startup->setChecked(settings().value(QStringLiteral("showNewFormDialog"), true).toBool());
        auto *create = new QPushButton(tr("C&reate"), this);
        create->setDefault(true);
        auto *open = new QPushButton(tr("&Open..."), this);
        auto *recent = new QPushButton(tr("&Recent"), this);
        auto *close = new QPushButton(tr("&Close"), this);
        auto *recentMenu = new QMenu(recent);
        for (const QString &f : settings().value(QStringLiteral("recentFiles")).toStringList())
            connect(recentMenu->addAction(f), &QAction::triggered, this, [this, f] {
                if (m_main->openFile(f))
                    accept();
            });
        recent->setMenu(recentMenu);
        recent->setEnabled(!recentMenu->isEmpty());
        // Embedded design: the device profiles of Qt Designer are not there, so the device list has only "None"; the
        // screen size sets the size of the new form.
        auto *embedded = new QGroupBox(tr("Embedded Design"), this);
        auto *device = new QComboBox(embedded);
        device->addItem(tr("None"));
        device->setEnabled(false);
        m_screenSize = new QComboBox(embedded);
        m_screenSize->addItem(tr("Default size"), QSize());
        for (const auto &s : {std::make_tuple(320, 240, "QVGA, Landscape"), std::make_tuple(240, 320, "QVGA, Portrait"),
                              std::make_tuple(640, 480, "VGA, Landscape"), std::make_tuple(480, 640, "VGA, Portrait"),
                              std::make_tuple(800, 600, "SVGA"), std::make_tuple(1024, 768, "XGA")})
            m_screenSize->addItem(
                tr("%1x%2 (%3)").arg(std::get<0>(s)).arg(std::get<1>(s)).arg(QLatin1String(std::get<2>(s))),
                QSize(std::get<0>(s), std::get<1>(s)));
        auto *embeddedLayout = new QFormLayout(embedded);
        embeddedLayout->addRow(tr("Device:"), device);
        embeddedLayout->addRow(tr("Screen Size:"), m_screenSize);
        auto *right = new QVBoxLayout;
        right->addWidget(m_preview, 1);
        right->addWidget(embedded);
        auto *top = new QHBoxLayout;
        top->addWidget(m_tree, 1);
        top->addLayout(right, 2);
        auto *buttons = new QHBoxLayout;
        buttons->addWidget(m_startup);
        buttons->addStretch();
        buttons->addWidget(open);
        buttons->addWidget(recent);
        buttons->addWidget(close);
        buttons->addWidget(create);
        auto *layout = new QVBoxLayout(this);
        layout->addLayout(top);
        layout->addLayout(buttons);
        resize(640, 400);
        connect(m_tree, &QTreeWidget::currentItemChanged, this, [this] { updatePreview(); });
        connect(m_screenSize, &QComboBox::currentIndexChanged, this, [this] { updatePreview(); });
        connect(m_tree, &QTreeWidget::itemDoubleClicked, this, [this] { createForm(); });
        connect(create, &QPushButton::clicked, this, [this] { createForm(); });
        connect(open, &QPushButton::clicked, this, [this] {
            const QString f = QFileDialog::getOpenFileName(this, tr("Open Form"), QString(),
                                                           tr("Designer Forms (*.ui);;All Files (*)"));
            if (!f.isEmpty() && m_main->openFile(f))
                accept();
        });
        connect(close, &QPushButton::clicked, this, &QDialog::reject);
        connect(this, &QDialog::finished, this,
                [this] { settings().setValue(QStringLiteral("showNewFormDialog"), m_startup->isChecked()); });
        m_tree->setCurrentItem(forms->child(0));
    }

private:
    void createForm() {
        QTreeWidgetItem *item = m_tree->currentItem();
        if (!item || !item->parent())
            return;
        if (m_main->newForm(sized(item->data(0, Qt::UserRole).toString())))
            accept();
    }
    void updatePreview() {
        QTreeWidgetItem *item = m_tree->currentItem();
        m_preview->clear();
        if (!item || !item->parent())
            return;
        const QPixmap pixmap = render(sized(item->data(0, Qt::UserRole).toString()), m_preview->size());
        if (!pixmap.isNull())
            m_preview->setPixmap(pixmap);
    }

    // The form with the size of the chosen screen: the geometry of its top-level widget (the first in the text).
    QString sized(QString contents) const {
        const QSize size = m_screenSize->currentData().toSize();
        if (!size.isValid())
            return contents;
        static const QRegularExpression width(QStringLiteral("<width>\\d+</width>"));
        static const QRegularExpression height(QStringLiteral("<height>\\d+</height>"));
        contents.replace(contents.indexOf(width),
                         contents.indexOf(QLatin1String("</width>")) + 8 - contents.indexOf(width),
                         QStringLiteral("<width>%1</width>").arg(size.width()));
        contents.replace(contents.indexOf(height),
                         contents.indexOf(QLatin1String("</height>")) + 9 - contents.indexOf(height),
                         QStringLiteral("<height>%1</height>").arg(size.height()));
        return contents;
    }

    // A picture of the form that the text describes, to fit the size.
    static QPixmap render(const QString &contents, const QSize &box) {
        FormWindow form;
        form.setAttribute(Qt::WA_DontShowOnScreen);
        form.setGridVisible(false);
        if (!form.setContents(contents))
            return {};
        form.clearSelection();
        form.resize(form.sizeHint());
        form.show();
        QCoreApplication::processEvents();
        const QPixmap content = form.grab();
        form.hide();
        // The picture has the pixels of the screen: with a scale factor it is larger than the form. It is shown as
        // it is, or smaller if it does not fit, in a thin frame with a shadow, as Qt Designer shows it.
        const qreal ratio = content.devicePixelRatio() > 0 ? content.devicePixelRatio() : 1.0;
        QPixmap form2 = content;
        const QSize fit = box - QSize(8, 8);
        if (QSizeF(content.size()) / ratio != QSizeF(content.size() / ratio).boundedTo(QSizeF(fit))) {
            form2 = content.scaled(QSizeF(fit * ratio).toSize(), Qt::KeepAspectRatio, Qt::SmoothTransformation);
            form2.setDevicePixelRatio(ratio);
        }
        const QSize logical = (QSizeF(form2.size()) / ratio).toSize();
        const int shadow = 5;
        QPixmap framed(
            QSizeF((logical.width() + 2 + shadow) * ratio, (logical.height() + 2 + shadow) * ratio).toSize());
        framed.setDevicePixelRatio(ratio);
        framed.fill(Qt::transparent);
        {
            QPainter p(&framed);
            for (int i = shadow; i > 0; --i)
                p.fillRect(QRect(i, i, logical.width() + 2, logical.height() + 2), QColor(0, 0, 0, 22));
            p.fillRect(QRect(0, 0, logical.width() + 2, logical.height() + 2),
                       QApplication::palette().color(QPalette::WindowText));
            p.drawPixmap(QRect(1, 1, logical.width(), logical.height()), form2);
        }
        return framed;
    }

    DesignerMainWindow *m_main;
    QTreeWidget *m_tree;
    QLabel *m_preview;
    QCheckBox *m_startup;
    QComboBox *m_screenSize;
};

} // namespace

// A form window in the MDI area. Closing it asks about unsaved changes.
class FormSubWindow : public QMdiSubWindow {
public:
    FormSubWindow(DesignerMainWindow *main, FormWindow *form) : m_main(main) {
        setWidget(form);
        setAttribute(Qt::WA_DeleteOnClose);
    }

protected:
    void closeEvent(QCloseEvent *event) override {
        if (FormWindow *f = formOf(this); f && !m_main->maybeSave(f)) {
            event->ignore();
            return;
        }
        QMdiSubWindow::closeEvent(event);
    }

private:
    DesignerMainWindow *m_main;
};

DesignerMainWindow::DesignerMainWindow(QWidget *parent)
    : QMainWindow(parent), m_area(new QMdiArea(this)), m_undoGroup(new QUndoGroup(this)) {
    setWindowTitle(tr("Nt Designer"));
    setCentralWidget(m_area);
    createDocks();
    createActions();
    createMenus();
    statusBar()->showMessage(tr("Ready"));
    connect(m_area, &QMdiArea::subWindowActivated, this, &DesignerMainWindow::formActivated);
    resize(1280, 800);
    loadSettings();
    auto *backupTimer = new QTimer(this);
    backupTimer->setInterval(30000);
    connect(backupTimer, &QTimer::timeout, this, &DesignerMainWindow::writeBackups);
    backupTimer->start();
    updateActions();
}

DesignerMainWindow::~DesignerMainWindow() {
    // The forms are deleted after this window's members, by ~QWidget(): their destroyed() handlers would use
    // m_backupIds when it is gone. Cut them off and remove the backups here.
    const QDir dir(backupDirectory());
    for (auto it = m_backupIds.cbegin(); it != m_backupIds.cend(); ++it) {
        disconnect(it.key(), &QObject::destroyed, this, nullptr);
        QFile::remove(dir.filePath(it.value() + QStringLiteral(".ui")));
        QFile::remove(dir.filePath(it.value() + QStringLiteral(".txt")));
    }
}

void DesignerMainWindow::createDocks() {
    auto dock = [this](const QString &title, const QString &name, QWidget *w, Qt::DockWidgetArea area) {
        auto *d = new QDockWidget(title, this);
        d->setObjectName(name);
        d->setWidget(w);
        addDockWidget(area, d);
        return d;
    };
    m_core = new QDesignerFormEditorInterface(this);
    m_core->setTopLevel(this);
    m_core->setExtensionManager(new QExtensionManager(m_core));
    m_plugins = new PluginManager(m_core, this);
    m_plugins->load(PluginManager::defaultPaths());
    m_plugins->addBuiltIn(ntDesignerWidgets());
    m_widgetBox = new WidgetBox(this);
    {
        QList<WidgetBoxCategory> categories = defaultWidgetBox();
        categories += m_plugins->categories();
        m_widgetBox->setCategories(categories);
    }
    m_inspector = new ObjectInspector(this);
    m_properties = new PropertyEditor(this);
    dock(tr("Widget Box"), QStringLiteral("widgetBox"), m_widgetBox, Qt::LeftDockWidgetArea);
    dock(tr("Object Inspector"), QStringLiteral("objectInspector"), m_inspector, Qt::RightDockWidgetArea);
    dock(tr("Property Editor"), QStringLiteral("propertyEditor"), m_properties, Qt::RightDockWidgetArea);
    m_signalSlots = new SignalSlotEditor(this);
    dock(tr("Signal/Slot Editor"), QStringLiteral("signalSlotEditor"), m_signalSlots, Qt::RightDockWidgetArea);
    m_actions = new ActionEditor(this);
    dock(tr("Action Editor"), QStringLiteral("actionEditor"), m_actions, Qt::RightDockWidgetArea);
    m_resources = new ResourceBrowser(this);
    QDockWidget *resourceDock =
        dock(tr("Resource Browser"), QStringLiteral("resourceBrowser"), m_resources, Qt::RightDockWidgetArea);
    // As in Qt's Designer: the three editors are tabs under the Property Editor, the Resource Browser in front.
    QDockWidget *signalDock = findChild<QDockWidget *>(QStringLiteral("signalSlotEditor"));
    QDockWidget *actionDock = findChild<QDockWidget *>(QStringLiteral("actionEditor"));
    tabifyDockWidget(signalDock, actionDock);
    tabifyDockWidget(actionDock, resourceDock);
    QTimer::singleShot(0, resourceDock, [resourceDock] { resourceDock->raise(); });
    connect(m_widgetBox, &WidgetBox::widgetActivated, this, &DesignerMainWindow::insertFromBox);
}

void DesignerMainWindow::createActions() {
    auto make = [this](const QString &text, const QKeySequence &shortcut) {
        auto *a = new QAction(text, this);
        if (!shortcut.isEmpty())
            a->setShortcut(shortcut);
        return a;
    };
    m_newAction = make(tr("&New..."), QKeySequence::New);
    m_openAction = make(tr("&Open..."), QKeySequence::Open);
    m_saveAction = make(tr("&Save"), QKeySequence::Save);
    m_saveAsAction = make(tr("Save &As..."), QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_S));
    m_closeAction = make(tr("&Close"), QKeySequence::Close);
    m_quitAction = make(tr("&Quit"), QKeySequence::Quit);
    m_undoAction = m_undoGroup->createUndoAction(this, tr("Undo"));
    m_undoAction->setShortcut(QKeySequence::Undo);
    m_redoAction = m_undoGroup->createRedoAction(this, tr("Redo"));
    m_redoAction->setShortcut(QKeySequence::Redo);
    m_cutAction = make(tr("Cu&t"), QKeySequence::Cut);
    m_copyAction = make(tr("&Copy"), QKeySequence::Copy);
    m_pasteAction = make(tr("&Paste"), QKeySequence::Paste);
    m_deleteAction = make(tr("&Delete"), QKeySequence());
    m_selectAllAction = make(tr("Select &All"), QKeySequence::SelectAll);
    m_previewAction = make(tr("&Preview..."), QKeySequence(Qt::CTRL | Qt::Key_R));
    m_raiseAction = make(tr("Bring to &Front"), QKeySequence());
    m_lowerAction = make(tr("Send to &Back"), QKeySequence());
    m_gridAction = make(tr("Show &Grid"), QKeySequence());
    m_gridAction->setCheckable(true);
    m_gridAction->setChecked(true);
    m_modeActions[0] = make(tr("Edit &Widgets"), QKeySequence(Qt::Key_F3));
    m_modeActions[1] = make(tr("Edit &Signals/Slots"), QKeySequence(Qt::Key_F4));
    m_modeActions[2] = make(tr("Edit &Buddies"), QKeySequence(Qt::Key_F5));
    m_modeActions[3] = make(tr("Edit &Tab Order"), QKeySequence(Qt::Key_F6));
    for (QAction *a : m_modeActions)
        a->setCheckable(true);
    m_snapAction = make(tr("&Snap to Grid"), QKeySequence());
    m_snapAction->setCheckable(true);
    m_snapAction->setChecked(true);
    m_layoutH = make(tr("Lay Out &Horizontally"), QKeySequence(Qt::CTRL | Qt::Key_1));
    m_layoutV = make(tr("Lay Out &Vertically"), QKeySequence(Qt::CTRL | Qt::Key_2));
    m_splitterH = make(tr("Lay Out Horizontally in S&plitter"), QKeySequence(Qt::CTRL | Qt::Key_3));
    m_splitterV = make(tr("Lay Out Vertically in Sp&litter"), QKeySequence(Qt::CTRL | Qt::Key_4));
    m_layoutGrid = make(tr("Lay Out in a &Grid"), QKeySequence(Qt::CTRL | Qt::Key_5));
    m_layoutForm = make(tr("Lay Out in a &Form Layout"), QKeySequence(Qt::CTRL | Qt::Key_6));
    m_breakLayout = make(tr("&Break Layout"), QKeySequence(Qt::CTRL | Qt::Key_0));
    m_adjustSize = make(tr("&Adjust Size"), QKeySequence(Qt::CTRL | Qt::Key_J));
    m_simplifyGrid = make(tr("Si&mplify Grid Layout"), QKeySequence());
    m_cascadeAction = make(tr("&Cascade"), QKeySequence());
    m_tileAction = make(tr("&Tile"), QKeySequence());
    m_aboutAction = make(tr("&About Nt Designer"), QKeySequence());
    m_aboutPluginsAction = make(tr("About &Plugins..."), QKeySequence());
    m_preferencesAction = make(tr("&Preferences..."), QKeySequence());
    m_fontsAction = make(tr("Additional Fonts..."), QKeySequence());
    m_formSettingsAction = make(tr("Form &Settings..."), QKeySequence());
    m_promotedAction = make(tr("Promoted &Widgets..."), QKeySequence());

    connect(m_newAction, &QAction::triggered, this, &DesignerMainWindow::newFormFromDialog);
    connect(m_openAction, &QAction::triggered, this, &DesignerMainWindow::openDialog);
    connect(m_saveAction, &QAction::triggered, this, [this] {
        if (m_current)
            save(m_current);
    });
    connect(m_saveAsAction, &QAction::triggered, this, [this] {
        if (m_current)
            saveAs(m_current);
    });
    connect(m_closeAction, &QAction::triggered, this, [this] {
        if (QMdiSubWindow *w = m_area->activeSubWindow())
            w->close();
    });
    connect(m_quitAction, &QAction::triggered, this, &QWidget::close);
    auto onForm = [this](QAction *a, void (FormWindow::*fn)()) {
        connect(a, &QAction::triggered, this, [this, fn] {
            if (m_current)
                (m_current->*fn)();
        });
    };
    onForm(m_cutAction, &FormWindow::cut);
    onForm(m_copyAction, &FormWindow::copy);
    onForm(m_pasteAction, &FormWindow::paste);
    onForm(m_deleteAction, &FormWindow::deleteSelection);
    onForm(m_selectAllAction, &FormWindow::selectAll);
    onForm(m_raiseAction, &FormWindow::raiseSelection);
    onForm(m_lowerAction, &FormWindow::lowerSelection);
    auto layoutAction = [this](QAction *a, LayoutKind kind) {
        connect(a, &QAction::triggered, this, [this, kind] {
            if (m_current)
                m_current->layOut(kind);
        });
    };
    layoutAction(m_layoutH, LayoutKind::Horizontal);
    layoutAction(m_layoutV, LayoutKind::Vertical);
    layoutAction(m_splitterH, LayoutKind::SplitterHorizontal);
    layoutAction(m_splitterV, LayoutKind::SplitterVertical);
    layoutAction(m_layoutGrid, LayoutKind::Grid);
    layoutAction(m_layoutForm, LayoutKind::Form);
    onForm(m_breakLayout, &FormWindow::breakLayout);
    onForm(m_adjustSize, &FormWindow::adjustSelectionSize);
    onForm(m_simplifyGrid, &FormWindow::simplifyGrid);
    for (int i = 0; i < 4; ++i)
        connect(m_modeActions[i], &QAction::triggered, this, [this, i] {
            if (m_current)
                m_current->setEditMode(static_cast<EditMode>(i));
            updateActions();
        });
    connect(m_previewAction, &QAction::triggered, this, &DesignerMainWindow::preview);
    connect(m_gridAction, &QAction::toggled, this, [this](bool on) {
        for (FormWindow *f : forms())
            f->setGridVisible(on);
    });
    connect(m_snapAction, &QAction::toggled, this, [this](bool on) {
        for (FormWindow *f : forms())
            f->setSnapToGrid(on);
    });
    connect(m_cascadeAction, &QAction::triggered, m_area, &QMdiArea::cascadeSubWindows);
    connect(m_tileAction, &QAction::triggered, m_area, &QMdiArea::tileSubWindows);
    connect(m_aboutAction, &QAction::triggered, this, &DesignerMainWindow::about);
    connect(m_preferencesAction, &QAction::triggered, this, &DesignerMainWindow::preferences);
    connect(m_fontsAction, &QAction::triggered, this, &DesignerMainWindow::additionalFonts);
    connect(m_formSettingsAction, &QAction::triggered, this, &DesignerMainWindow::formSettings);
    connect(m_promotedAction, &QAction::triggered, this, &DesignerMainWindow::promotedWidgets);
    connect(m_aboutPluginsAction, &QAction::triggered, this, &DesignerMainWindow::aboutPlugins);
}

void DesignerMainWindow::createMenus() {
    QMenu *file = menuBar()->addMenu(tr("&File"));
    file->addAction(m_newAction);
    file->addAction(m_openAction);
    m_recentMenu = file->addMenu(tr("&Recent Forms"));
    file->addSeparator();
    file->addAction(m_saveAction);
    file->addAction(m_saveAsAction);
    file->addSeparator();
    file->addAction(m_closeAction);
    file->addAction(m_quitAction);
    QMenu *edit = menuBar()->addMenu(tr("&Edit"));
    edit->addAction(m_undoAction);
    edit->addAction(m_redoAction);
    edit->addSeparator();
    edit->addAction(m_cutAction);
    edit->addAction(m_copyAction);
    edit->addAction(m_pasteAction);
    edit->addAction(m_deleteAction);
    edit->addSeparator();
    edit->addAction(m_selectAllAction);
    edit->addSeparator();
    for (QAction *a : m_modeActions)
        edit->addAction(a);
    QMenu *form = menuBar()->addMenu(tr("F&orm"));
    form->addAction(m_previewAction);
    form->addSeparator();
    form->addAction(m_raiseAction);
    form->addAction(m_lowerAction);
    form->addSeparator();
    form->addAction(m_layoutH);
    form->addAction(m_layoutV);
    form->addAction(m_splitterH);
    form->addAction(m_splitterV);
    form->addAction(m_layoutGrid);
    form->addAction(m_layoutForm);
    form->addAction(m_breakLayout);
    form->addAction(m_adjustSize);
    form->addAction(m_simplifyGrid);
    form->addSeparator();
    form->addAction(m_gridAction);
    form->addAction(m_snapAction);
    form->addSeparator();
    form->addAction(m_promotedAction);
    form->addAction(m_formSettingsAction);
    QMenu *settingsMenu = menuBar()->addMenu(tr("&Settings"));
    settingsMenu->addAction(m_preferencesAction);
    settingsMenu->addAction(m_fontsAction);
    QMenu *window = menuBar()->addMenu(tr("&Window"));
    window->addAction(m_cascadeAction);
    window->addAction(m_tileAction);
    QMenu *help = menuBar()->addMenu(tr("&Help"));
    help->addAction(m_aboutPluginsAction);
    help->addAction(m_aboutAction);
    QToolBar *fileBar = addToolBar(tr("File"));
    fileBar->setObjectName(QStringLiteral("fileToolBar"));
    fileBar->addAction(m_newAction);
    fileBar->addAction(m_openAction);
    fileBar->addAction(m_saveAction);
    QToolBar *formBar = addToolBar(tr("Form"));
    formBar->setObjectName(QStringLiteral("formToolBar"));
    for (QAction *a :
         {m_layoutH, m_layoutV, m_splitterH, m_splitterV, m_layoutGrid, m_layoutForm, m_breakLayout, m_adjustSize})
        formBar->addAction(a);
    QToolBar *editBar = addToolBar(tr("Edit"));
    editBar->setObjectName(QStringLiteral("editToolBar"));
    editBar->addAction(m_undoAction);
    editBar->addAction(m_redoAction);
    editBar->addSeparator();
    editBar->addAction(m_cutAction);
    editBar->addAction(m_copyAction);
    editBar->addAction(m_pasteAction);
    editBar->addSeparator();
    for (QAction *a : m_modeActions)
        editBar->addAction(a);
    editBar->addSeparator();
    editBar->addAction(m_previewAction);
    for (QToolBar *bar : {fileBar, formBar, editBar})
        bar->setIconSize(QSize(32, 32));
    applyActionIcons();
    updateRecent();
}

namespace {

// The colours of the icon roles (doc: the Nt Designer icon colours), for a dark and a light desktop.
enum class IconRole { File, Edit, Layout, Mode, Primary, Danger };

QColor roleColor(IconRole role, bool dark) {
    switch (role) {
    case IconRole::File:
        return dark ? QColor(0x3F, 0xD9, 0xB4) : QColor(0x13, 0x97, 0x7F);
    case IconRole::Edit:
        return dark ? QColor(0xA6, 0xCD, 0xC3) : QColor(0x0B, 0x2E, 0x27);
    case IconRole::Layout:
        return dark ? QColor(0x2B, 0xB8, 0x94) : QColor(0x0C, 0x66, 0x55);
    case IconRole::Mode:
        return dark ? QColor(Qt::white) : QColor(0x0B, 0x2E, 0x27);
    case IconRole::Primary:
        return QColor(Qt::white);
    case IconRole::Danger:
        return dark ? QColor(0xE5, 0x73, 0x6A) : QColor(0xB8, 0x3A, 0x2E);
    }
    return QColor();
}

// An icon of the Nt icon font in the colour of its role: dimmed when disabled; the Primary role sits on a teal tile and
// a checked Mode action on a teal one with a rim.
QIcon roleIcon(const QString &name, IconRole role, bool dark, bool checkable = false) {
    // The outlined style, as the light lines of Qt Designer's tool bars; the solid one looked heavy.
    const QIconFont::Style style = QIconFont::Regular;
    if (!QIconFont::hasIcon(name))
        return QIcon();
    const QColor color = roleColor(role, dark);
    const QColor teal(0x13, 0x97, 0x7F);
    QIcon icon;
    for (int extent : {16, 24, 32, 48, 64}) {
        const qreal ratio = 2.0;
        const int px = int(extent * ratio);
        const bool onTile = role == IconRole::Primary;
        QPixmap glyph = QIconFont::pixmap(name, int(extent * (onTile ? 1.0 : 1.45)), color, style, ratio);
        auto compose = [&](const QColor &fill, int alpha, bool rim, qreal opacity) {
            QPixmap out(px, px);
            out.fill(Qt::transparent);
            out.setDevicePixelRatio(ratio);
            QPainter p(&out);
            p.setRenderHint(QPainter::Antialiasing);
            if (fill.isValid()) {
                QColor f = fill;
                f.setAlpha(alpha);
                p.setPen(Qt::NoPen);
                p.setBrush(f);
                p.drawRoundedRect(QRectF(0.5, 0.5, extent - 1.0, extent - 1.0), extent * 0.19, extent * 0.19);
                if (rim) {
                    p.setPen(QPen(fill, 1.5));
                    p.setBrush(Qt::NoBrush);
                    p.drawRoundedRect(QRectF(0.75, 0.75, extent - 1.5, extent - 1.5), extent * 0.19, extent * 0.19);
                }
            }
            p.setOpacity(opacity);
            p.drawPixmap(QPointF((extent - glyph.width() / ratio) / 2, (extent - glyph.height() / ratio) / 2), glyph);
            return out;
        };
        const bool tile = role == IconRole::Primary;
        icon.addPixmap(compose(tile ? teal : QColor(), 255, false, 1.0), QIcon::Normal, QIcon::Off);
        icon.addPixmap(compose(tile ? teal : QColor(), 255, false, 0.35), QIcon::Disabled, QIcon::Off);
        if (checkable)
            icon.addPixmap(compose(dark ? QColor(0x3F, 0xD9, 0xB4) : teal, 72, true, 1.0), QIcon::Normal, QIcon::On);
    }
    return icon;
}

} // namespace

void DesignerMainWindow::applyActionIcons() {
    const bool dark = palette().color(QPalette::Window).lightness() < 128;
    struct Entry {
        QAction *action;
        const char *icon;
        IconRole role;
    };
    const Entry entries[] = {
        {m_newAction, "document-new", IconRole::File},
        {m_openAction, "folder-open", IconRole::File},
        {m_saveAction, "document-save", IconRole::File},
        {m_saveAsAction, "document-save-as", IconRole::File},
        {m_closeAction, "window-close", IconRole::File},
        {m_undoAction, "edit-undo", IconRole::Edit},
        {m_redoAction, "edit-redo", IconRole::Edit},
        {m_cutAction, "edit-cut", IconRole::Edit},
        {m_copyAction, "edit-copy", IconRole::Edit},
        {m_pasteAction, "edit-paste", IconRole::Edit},
        {m_selectAllAction, "edit-select-all", IconRole::Edit},
        {m_deleteAction, "edit-clear", IconRole::Danger},
        {m_layoutH, "arrows-left-right", IconRole::Layout},
        {m_layoutV, "arrows-up-down", IconRole::Layout},
        {m_splitterH, "grip", IconRole::Layout},
        {m_splitterV, "up-down", IconRole::Layout},
        {m_layoutGrid, "table-cells", IconRole::Layout},
        {m_layoutForm, "table-list", IconRole::Layout},
        {m_breakLayout, "link-slash", IconRole::Layout},
        {m_adjustSize, "up-right-and-down-left-from-center", IconRole::Layout},
        {m_raiseAction, "arrow-up-long", IconRole::Layout},
        {m_lowerAction, "arrow-down-long", IconRole::Layout},
        {m_modeActions[0], "object-select", IconRole::Mode},
        {m_modeActions[1], "bolt-lightning", IconRole::Mode},
        {m_modeActions[2], "insert-link", IconRole::Mode},
        {m_modeActions[3], "list-ol", IconRole::Mode},
        {m_previewAction, "circle-play", IconRole::Primary},
    };
    // The actions with a drawn icon (assets/designer-icons/Action_*.svg) use it; the others the tinted font icon.
    const std::pair<QAction *, const char *> drawn[] = {{m_newAction, "Action_New"},
                                                        {m_openAction, "Action_Open"},
                                                        {m_saveAction, "Action_Save"},
                                                        {m_undoAction, "Action_Undo"},
                                                        {m_redoAction, "Action_Redo"},
                                                        {m_cutAction, "Action_Cut"},
                                                        {m_copyAction, "Action_Copy"},
                                                        {m_pasteAction, "Action_Paste"},
                                                        {m_deleteAction, "Action_Delete"},
                                                        {m_previewAction, "Action_Preview"},
                                                        {m_closeAction, "Action_Close"},
                                                        {m_layoutH, "Action_LayoutH"},
                                                        {m_layoutV, "Action_LayoutV"},
                                                        {m_layoutGrid, "Action_LayoutGrid"},
                                                        {m_layoutForm, "Action_LayoutForm"},
                                                        {m_splitterH, "Action_SplitterH"},
                                                        {m_splitterV, "Action_SplitterV"},
                                                        {m_breakLayout, "Action_BreakLayout"},
                                                        {m_adjustSize, "Action_AdjustSize"},
                                                        {m_raiseAction, "Action_Raise"},
                                                        {m_lowerAction, "Action_Lower"},
                                                        {m_modeActions[0], "Action_ModeWidgets"},
                                                        {m_modeActions[1], "Action_ModeSignals"},
                                                        {m_modeActions[2], "Action_ModeBuddies"},
                                                        {m_modeActions[3], "Action_ModeTabOrder"}};
    for (const auto &d : drawn)
        if (d.first)
            d.first->setIcon(QtDesignerPrivate::drawnDesignerIcon(QString::fromLatin1(d.second)));
    for (const Entry &e : entries)
        if (e.action && e.action->icon().isNull())
            e.action->setIcon(roleIcon(QString::fromLatin1(e.icon), e.role, dark, e.action->isCheckable()));
}

void DesignerMainWindow::changeEvent(QEvent *event) {
    QMainWindow::changeEvent(event);
    if (event->type() == QEvent::PaletteChange)
        applyActionIcons();
}

QList<FormWindow *> DesignerMainWindow::forms() const {
    QList<FormWindow *> result;
    for (QMdiSubWindow *w : m_area->subWindowList())
        if (FormWindow *f = formOf(w))
            result << f;
    return result;
}

FormWindow *DesignerMainWindow::currentForm() const { return m_current; }

QString DesignerMainWindow::backupDirectory() const {
    return m_backupDir.isEmpty()
               ? QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + QStringLiteral("/ntdesigner-backups")
               : m_backupDir;
}

void DesignerMainWindow::writeBackups() {
    const QDir dir(backupDirectory());
    for (FormWindow *form : forms()) {
        QString id = m_backupIds.value(form);
        if (id.isEmpty()) {
            id = QStringLiteral("%1-%2").arg(QCoreApplication::applicationPid()).arg(++m_backupCounter);
            m_backupIds.insert(form, id);
            connect(form, &QObject::destroyed, this, [this, form, id] {
                m_backupIds.remove(form);
                const QDir d(backupDirectory());
                QFile::remove(d.filePath(id + QStringLiteral(".ui")));
                QFile::remove(d.filePath(id + QStringLiteral(".txt")));
            });
        }
        const QString body = dir.filePath(id + QStringLiteral(".ui")), note = dir.filePath(id + QStringLiteral(".txt"));
        if (!form->isDirty()) {
            QFile::remove(body);
            QFile::remove(note);
            continue;
        }
        QDir().mkpath(dir.path());
        QSaveFile out(body);
        if (out.open(QIODevice::WriteOnly)) {
            out.write(form->contents().toUtf8());
            out.commit();
        }
        QSaveFile name(note);
        if (name.open(QIODevice::WriteOnly)) {
            name.write(form->fileName().toUtf8());
            name.commit();
        }
    }
}

int DesignerMainWindow::restoreBackups() {
    const QDir dir(backupDirectory());
    int restored = 0;
    const QFileInfoList backups = dir.entryInfoList({QStringLiteral("*.ui")}, QDir::Files, QDir::Name);
    for (const QFileInfo &info : backups) {
        const QString id = info.completeBaseName();
        const qint64 pid = id.section(QLatin1Char('-'), 0, 0).toLongLong();
        // A program that still runs owns its backups; /proc tells on Linux, elsewhere they are taken as left over.
        if (pid == QCoreApplication::applicationPid() ||
            (pid > 0 && QFileInfo::exists(QStringLiteral("/proc/%1").arg(pid))))
            continue;
        QFile body(info.filePath());
        if (!body.open(QIODevice::ReadOnly))
            continue;
        const QString text = QString::fromUtf8(body.readAll());
        body.close();
        QString original;
        if (QFile note(dir.filePath(id + QStringLiteral(".txt"))); note.open(QIODevice::ReadOnly))
            original = QString::fromUtf8(note.readAll());
        if (FormWindow *form = newForm(text)) {
            if (!original.isEmpty())
                form->setFileName(original);
            ++restored;
        }
        QFile::remove(info.filePath());
        QFile::remove(dir.filePath(id + QStringLiteral(".txt")));
    }
    return restored;
}

void DesignerMainWindow::watchFile(const QString &fileName) {
    if (!m_watcher) {
        m_watcher = new QFileSystemWatcher(this);
        connect(m_watcher, &QFileSystemWatcher::fileChanged, this, [this](const QString &path) {
            reloadIfChanged(path);
            // A program that saves by replacing the file makes the watcher lose it.
            if (QFileInfo::exists(path) && !m_watcher->files().contains(path))
                m_watcher->addPath(path);
        });
    }
    if (!fileName.isEmpty() && QFileInfo::exists(fileName) && !m_watcher->files().contains(fileName))
        m_watcher->addPath(fileName);
}

bool DesignerMainWindow::reloadIfChanged(const QString &fileName) {
    FormWindow *form = nullptr;
    for (FormWindow *f : forms())
        if (f->fileName() == fileName)
            form = f;
    QFile file(fileName);
    if (!form || !file.open(QIODevice::ReadOnly))
        return false;
    const QString text = QString::fromUtf8(file.readAll());
    if (text == form->contents())
        return false;
    const bool modified = form->isDirty();
    const bool reload =
        m_reloadPrompt
            ? m_reloadPrompt(fileName, modified)
            : QMessageBox::question(this, tr("File Changed"),
                                    modified ? tr("%1 was changed by another program, and the form here has unsaved "
                                                  "changes. Reload it and lose them?")
                                                   .arg(fileName)
                                             : tr("%1 was changed by another program. Reload it?").arg(fileName)) ==
                  QMessageBox::Yes;
    if (!reload || !form->setContents(text))
        return false;
    form->setDirty(false);
    return true;
}

void DesignerMainWindow::addForm(FormWindow *form) {
    form->setGridVisible(m_gridAction->isChecked());
    form->setSnapToGrid(m_snapAction->isChecked());
    form->setGrid(m_gridSize);
    m_undoGroup->addStack(form->commandHistory());
    auto *window = new FormSubWindow(this, form);
    m_area->addSubWindow(window);
    connect(form, &FormWindow::fileNameChanged, this, [this, window](const QString &name) {
        updateTitle(window);
        watchFile(name);
    });
    watchFile(form->fileName());
    connect(form, &FormWindow::windowModifiedChanged, this, [this, window] { updateTitle(window); });
    connect(form, &FormWindow::changed, this, [this] { updateActions(); });
    connect(form, &FormWindow::selectionChanged, this, [this] { updateActions(); });
    updateTitle(window);
    if (form->mainContainer())
        form->setSelection({form->mainContainer()});
    window->show();
    window->adjustSize();
    m_area->setActiveSubWindow(window);
    form->setFocus();
}

void DesignerMainWindow::updateTitle(QMdiSubWindow *window) {
    FormWindow *f = formOf(window);
    if (!f)
        return;
    QString name = f->fileName().isEmpty() ? (f->mainContainer() ? f->mainContainer()->objectName() : tr("Untitled"))
                                           : QFileInfo(f->fileName()).fileName();
    window->setWindowTitle(f->isDirty() ? name + QStringLiteral(" *") : name);
}

FormWindow *DesignerMainWindow::newForm(const QString &contents) {
    auto *form = new FormWindow;
    QString error;
    QBuffer buffer;
    buffer.setData(contents.toUtf8());
    buffer.open(QIODevice::ReadOnly);
    if (!form->setContents(&buffer, &error)) {
        QMessageBox::warning(this, tr("New Form"), error);
        delete form;
        return nullptr;
    }
    form->setDirty(true);
    addForm(form);
    return form;
}

FormWindow *DesignerMainWindow::openFile(const QString &fileName) {
    const QString canonical = QFileInfo(fileName).absoluteFilePath();
    for (QMdiSubWindow *w : m_area->subWindowList())
        if (FormWindow *f = formOf(w); f && f->fileName() == canonical) {
            m_area->setActiveSubWindow(w);
            return f;
        }
    QFile file(canonical);
    if (!file.open(QIODevice::ReadOnly)) {
        QMessageBox::warning(this, tr("Open Form"), tr("Cannot read %1: %2").arg(canonical, file.errorString()));
        return nullptr;
    }
    auto *form = new FormWindow;
    QString error;
    if (!form->setContents(&file, &error)) {
        QMessageBox::warning(this, tr("Open Form"), tr("%1 is not a form: %2").arg(canonical, error));
        delete form;
        return nullptr;
    }
    form->setFileName(canonical);
    addForm(form);
    addRecent(canonical);
    return form;
}

void DesignerMainWindow::openDialog() {
    const QStringList files =
        QFileDialog::getOpenFileNames(this, tr("Open Form"), QString(), tr("Designer Forms (*.ui);;All Files (*)"));
    for (const QString &f : files)
        openFile(f);
}

bool DesignerMainWindow::showNewFormDialog() {
    NewFormDialog dialog(this);
    return dialog.exec() == QDialog::Accepted;
}

void DesignerMainWindow::newFormFromDialog() { showNewFormDialog(); }

bool DesignerMainWindow::save(FormWindow *form) {
    if (form->fileName().isEmpty())
        return saveAs(form);
    QString error;
    if (!form->save(&error)) {
        QMessageBox::warning(this, tr("Save Form"), error);
        return false;
    }
    statusBar()->showMessage(tr("Saved %1").arg(form->fileName()), 3000);
    return true;
}

bool DesignerMainWindow::saveAs(FormWindow *form) {
    QString suggested = form->fileName();
    if (suggested.isEmpty() && form->mainContainer())
        suggested = form->mainContainer()->objectName().toLower() + QStringLiteral(".ui");
    const QString file = QFileDialog::getSaveFileName(this, tr("Save Form As"), suggested, tr("Designer Forms (*.ui)"));
    if (file.isEmpty())
        return false;
    QString error;
    if (!form->saveAs(file, &error)) {
        QMessageBox::warning(this, tr("Save Form"), error);
        return false;
    }
    addRecent(file);
    return true;
}

bool DesignerMainWindow::maybeSave(FormWindow *form) {
    if (!form->isDirty())
        return true;
    const QString name =
        form->fileName().isEmpty() ? form->mainContainer()->objectName() : QFileInfo(form->fileName()).fileName();
    const auto answer = QMessageBox::warning(this, tr("Save Changes"),
                                             tr("%1 has been modified.\nDo you want to save the changes?").arg(name),
                                             QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel);
    if (answer == QMessageBox::Cancel)
        return false;
    return answer == QMessageBox::Discard || save(form);
}

bool DesignerMainWindow::closeAllForms() {
    for (QMdiSubWindow *w : m_area->subWindowList())
        if (!w->close())
            return false;
    return true;
}

static void applyToolWindowFont(QMainWindow *window);

// The window state, the grid and the preferences come back from the last run.
void DesignerMainWindow::loadSettings() {
    QSettings s(QStringLiteral("Nt"), QStringLiteral("ntdesigner"));
    m_gridSize = QSize(qBound(2, s.value(QStringLiteral("gridX"), 10).toInt(), 100),
                       qBound(2, s.value(QStringLiteral("gridY"), 10).toInt(), 100));
    m_gridAction->setChecked(s.value(QStringLiteral("showGrid"), true).toBool());
    m_snapAction->setChecked(s.value(QStringLiteral("snapToGrid"), true).toBool());
    restoreGeometry(s.value(QStringLiteral("windowGeometry")).toByteArray());
    // Version 3: the editors are tabs on the right, under the Property Editor, as in Qt's Designer. A state saved
    // with them at the bottom (version 2) or side by side is not restored.
    restoreState(s.value(QStringLiteral("windowState")).toByteArray(), 3);
    applyToolWindowFont(this);
    loadAdditionalFonts();
}

// The additional fonts of the last run; a file that is gone or no longer loads is dropped from the list.
void DesignerMainWindow::loadAdditionalFonts() {
    const QStringList files = settings().value(QStringLiteral("additionalFonts")).toStringList();
    for (const QString &file : files) {
        const int id = QFontDatabase::addApplicationFont(file);
        if (id >= 0)
            m_appFonts.append({file, id});
    }
    if (m_appFonts.size() != files.size())
        saveAdditionalFonts();
}

void DesignerMainWindow::saveAdditionalFonts() {
    settings().setValue(QStringLiteral("additionalFonts"), additionalFontFiles());
    settings().sync();
}

QStringList DesignerMainWindow::additionalFontFiles() const {
    QStringList files;
    for (const auto &f : m_appFonts)
        files.append(f.first);
    return files;
}

QStringList DesignerMainWindow::additionalFontFamilies(const QString &fileName) const {
    for (const auto &f : m_appFonts)
        if (f.first == fileName)
            return QFontDatabase::applicationFontFamilies(f.second);
    return {};
}

bool DesignerMainWindow::addAdditionalFont(const QString &fileName) {
    const QString file = QFileInfo(fileName).absoluteFilePath();
    if (additionalFontFiles().contains(file))
        return false;
    const int id = QFontDatabase::addApplicationFont(file);
    if (id < 0)
        return false;
    m_appFonts.append({file, id});
    saveAdditionalFonts();
    return true;
}

void DesignerMainWindow::removeAdditionalFont(const QString &fileName) {
    for (qsizetype i = 0; i < m_appFonts.size(); ++i) {
        if (m_appFonts.at(i).first == fileName) {
            QFontDatabase::removeApplicationFont(m_appFonts.at(i).second);
            m_appFonts.removeAt(i);
            saveAdditionalFonts();
            return;
        }
    }
}

void DesignerMainWindow::removeAllAdditionalFonts() {
    for (const auto &f : m_appFonts)
        QFontDatabase::removeApplicationFont(f.second);
    m_appFonts.clear();
    saveAdditionalFonts();
}

// Settings > Additional Fonts, as in Qt Designer: the files with their families under them, and buttons to add
// files, remove the selected one and remove them all.
void DesignerMainWindow::additionalFonts() {
    QDialog dialog(this);
    dialog.setWindowTitle(tr("Additional Fonts \u2014 Nt Designer"));
    auto *panel = new QFrame(&dialog);
    panel->setFrameShape(QFrame::StyledPanel);
    auto *tree = new QTreeWidget(panel);
    tree->setHeaderLabels({tr("Fonts")});
    tree->setRootIsDecorated(true);
    auto *line = new QFrame(panel);
    line->setFrameShape(QFrame::HLine);
    line->setFrameShadow(QFrame::Sunken);
    const bool dark = palette().color(QPalette::Window).lightness() < 128;
    auto button = [&](const char *icon, IconRole role, const QString &tip) {
        auto *b = new QToolButton(panel);
        b->setIcon(roleIcon(QString::fromLatin1(icon), role, dark));
        b->setIconSize(QSize(20, 20));
        b->setToolTip(tip);
        return b;
    };
    QToolButton *add = button("plus", IconRole::File, tr("Add font files"));
    QToolButton *remove = button("minus", IconRole::Edit, tr("Remove current font file"));
    QToolButton *removeAll = button("ban", IconRole::Danger, tr("Remove all font files"));
    auto *buttons = new QHBoxLayout;
    buttons->addWidget(add);
    buttons->addWidget(remove);
    buttons->addWidget(removeAll);
    buttons->addStretch();
    auto *panelLayout = new QVBoxLayout(panel);
    panelLayout->addWidget(tree);
    panelLayout->addWidget(line);
    panelLayout->addLayout(buttons);
    auto *box = new QDialogButtonBox(QDialogButtonBox::Close, &dialog);
    connect(box, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    auto *layout = new QVBoxLayout(&dialog);
    layout->addWidget(panel);
    layout->addWidget(box);

    // The file of an item: its own, or its parent's for a family.
    auto fileOf = [](QTreeWidgetItem *item) {
        if (item && item->parent())
            item = item->parent();
        return item ? item->data(0, Qt::UserRole).toString() : QString();
    };
    auto refill = [&] {
        tree->clear();
        for (const QString &file : additionalFontFiles()) {
            auto *item = new QTreeWidgetItem(tree, {QFileInfo(file).fileName()});
            item->setData(0, Qt::UserRole, file);
            item->setToolTip(0, QDir::toNativeSeparators(file));
            for (const QString &family : additionalFontFamilies(file))
                new QTreeWidgetItem(item, {family});
            item->setExpanded(true);
        }
        remove->setEnabled(!fileOf(tree->currentItem()).isEmpty());
        removeAll->setEnabled(!m_appFonts.isEmpty());
    };
    connect(tree, &QTreeWidget::currentItemChanged, &dialog,
            [&] { remove->setEnabled(!fileOf(tree->currentItem()).isEmpty()); });
    connect(add, &QToolButton::clicked, &dialog, [&] {
        const QString dir = settings().value(QStringLiteral("additionalFontsDir")).toString();
        const QStringList files =
            QFileDialog::getOpenFileNames(&dialog, tr("Add Font Files"), dir, tr("Font files (*.ttf *.otf *.ttc)"));
        if (files.isEmpty())
            return;
        settings().setValue(QStringLiteral("additionalFontsDir"), QFileInfo(files.first()).absolutePath());
        QStringList failed;
        for (const QString &file : files)
            if (!addAdditionalFont(file) && !additionalFontFiles().contains(QFileInfo(file).absoluteFilePath()))
                failed.append(QDir::toNativeSeparators(file));
        refill();
        if (!failed.isEmpty())
            QMessageBox::warning(&dialog, tr("Error Adding Fonts"),
                                 tr("There is no font in these files:\n%1").arg(failed.join(QLatin1Char('\n'))));
    });
    connect(remove, &QToolButton::clicked, &dialog, [&] {
        const QString file = fileOf(tree->currentItem());
        if (file.isEmpty())
            return;
        removeAdditionalFont(file);
        refill();
    });
    connect(removeAll, &QToolButton::clicked, &dialog, [&] {
        if (QMessageBox::question(&dialog, tr("Remove Fonts"), tr("Would you like to remove all fonts?")) !=
            QMessageBox::Yes)
            return;
        removeAllAdditionalFonts();
        refill();
    });
    refill();
    dialog.resize(320, 360);
    dialog.exec();
}

void DesignerMainWindow::saveSettings() {
    QSettings s(QStringLiteral("Nt"), QStringLiteral("ntdesigner"));
    s.setValue(QStringLiteral("gridX"), m_gridSize.width());
    s.setValue(QStringLiteral("gridY"), m_gridSize.height());
    s.setValue(QStringLiteral("showGrid"), m_gridAction->isChecked());
    s.setValue(QStringLiteral("snapToGrid"), m_snapAction->isChecked());
    s.setValue(QStringLiteral("windowGeometry"), saveGeometry());
    s.setValue(QStringLiteral("windowState"), saveState(3));
    s.sync();
}

// The font of the tool windows (the docks), if the preferences set one.
static void applyToolWindowFont(QMainWindow *window) {
    QSettings &s = settings();
    QFont font;
    const bool use = s.value(QStringLiteral("toolFontEnabled"), false).toBool();
    if (use) {
        font = QFont(s.value(QStringLiteral("toolFontFamily"), QApplication::font().family()).toString(),
                     s.value(QStringLiteral("toolFontSize"), QApplication::font().pointSize()).toInt());
        const QString style = s.value(QStringLiteral("toolFontStyle")).toString();
        font.setBold(style.contains(QLatin1String("Bold")));
        font.setItalic(style.contains(QLatin1String("Italic")));
    }
    for (QDockWidget *dock : window->findChildren<QDockWidget *>()) {
        if (use)
            dock->setFont(font);
        else
            dock->setFont(QFont());
    }
}

void DesignerMainWindow::preferences() {
    QDialog dialog(this);
    dialog.setWindowTitle(tr("Preferences \u2014 Nt Designer"));
    QSettings &store = settings();
    auto *tabs = new QTabWidget(&dialog);

    // Appearance: the user interface mode and the font of the tool windows.
    auto *appearance = new QWidget(tabs);
    auto *mode = new QGroupBox(tr("User Interface Mode"), appearance);
    auto *modeBox = new QComboBox(mode);
    modeBox->addItem(tr("Docked Window"));
    auto *modeLayout = new QVBoxLayout(mode);
    modeLayout->addWidget(modeBox);
    auto *fontGroup = new QGroupBox(tr("Toolwindow Font"), appearance);
    fontGroup->setCheckable(true);
    auto *family = new QFontComboBox(fontGroup);
    family->setCurrentFont(
        QFont(store.value(QStringLiteral("toolFontFamily"), QApplication::font().family()).toString()));
    auto *style = new QComboBox(fontGroup);
    style->addItems({tr("Regular"), tr("Bold"), tr("Italic"), tr("Bold Italic")});
    style->setCurrentIndex(
        qMax(0, style->findText(store.value(QStringLiteral("toolFontStyle"), tr("Regular")).toString())));
    auto *size = new QSpinBox(fontGroup);
    size->setRange(4, 72);
    size->setValue(store.value(QStringLiteral("toolFontSize"), QApplication::font().pointSize()).toInt());
    auto *sample = new QLineEdit(QStringLiteral("AaBbzZ"), fontGroup);
    sample->setReadOnly(true);
    auto showSample = [family, style, size, sample] {
        QFont f(family->currentFont().family(), size->value());
        f.setBold(style->currentText().contains(QLatin1String("Bold")));
        f.setItalic(style->currentText().contains(QLatin1String("Italic")));
        sample->setFont(f);
    };
    showSample();
    connect(family, &QFontComboBox::currentFontChanged, &dialog, showSample);
    connect(style, &QComboBox::currentIndexChanged, &dialog, showSample);
    connect(size, &QSpinBox::valueChanged, &dialog, showSample);
    auto *fontLayout = new QFormLayout(fontGroup);
    fontLayout->addRow(tr("&Family"), family);
    fontLayout->addRow(tr("&Style"), style);
    fontLayout->addRow(tr("Point &size"), size);
    fontLayout->addRow(sample);
    // After its children exist, which it enables or disables.
    fontGroup->setChecked(store.value(QStringLiteral("toolFontEnabled"), false).toBool());
    auto *appearanceLayout = new QVBoxLayout(appearance);
    appearanceLayout->addWidget(mode);
    appearanceLayout->addWidget(fontGroup);
    appearanceLayout->addStretch();
    tabs->addTab(appearance, tr("Appearance"));

    // Template Paths: the directories whose forms are offered by the New Form dialog.
    auto *paths = new QWidget(tabs);
    auto *pathList = new QListWidget(paths);
    pathList->addItems(store.value(QStringLiteral("templatePaths")).toStringList());
    auto *addPath = new QPushButton(tr("&Add..."), paths);
    auto *removePath = new QPushButton(tr("&Remove"), paths);
    removePath->setEnabled(false);
    connect(pathList, &QListWidget::currentRowChanged, &dialog,
            [removePath](int row) { removePath->setEnabled(row >= 0); });
    connect(addPath, &QPushButton::clicked, &dialog, [&dialog, pathList] {
        const QString dir = QFileDialog::getExistingDirectory(&dialog, tr("Template Path"));
        if (!dir.isEmpty() && pathList->findItems(dir, Qt::MatchExactly).isEmpty())
            pathList->addItem(dir);
    });
    connect(removePath, &QPushButton::clicked, &dialog,
            [pathList] { delete pathList->takeItem(pathList->currentRow()); });
    auto *pathButtons = new QVBoxLayout;
    pathButtons->addWidget(addPath);
    pathButtons->addWidget(removePath);
    pathButtons->addStretch();
    auto *pathsLayout = new QHBoxLayout(paths);
    pathsLayout->addWidget(pathList, 1);
    pathsLayout->addLayout(pathButtons);
    tabs->addTab(paths, tr("Template Paths"));

    // Forms: the grid of new and open forms.
    auto *formsPage = new QWidget(tabs);
    auto *grid = new QGroupBox(tr("Default Grid"), formsPage);
    auto *x = new QSpinBox(grid);
    auto *y = new QSpinBox(grid);
    for (QSpinBox *b : {x, y}) {
        b->setRange(2, 100);
        b->setSuffix(tr(" px"));
    }
    x->setValue(m_gridSize.width());
    y->setValue(m_gridSize.height());
    auto *show = new QCheckBox(tr("&Visible in forms"), grid);
    show->setChecked(m_gridAction->isChecked());
    auto *snap = new QCheckBox(tr("&Snap to grid"), grid);
    snap->setChecked(m_snapAction->isChecked());
    auto *gridLayout = new QFormLayout(grid);
    gridLayout->addRow(tr("&Horizontal:"), x);
    gridLayout->addRow(tr("&Vertical:"), y);
    gridLayout->addRow(show);
    gridLayout->addRow(snap);
    auto *formsLayout = new QVBoxLayout(formsPage);
    formsLayout->addWidget(grid);
    formsLayout->addStretch();
    tabs->addTab(formsPage, tr("Forms"));

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    auto *layout = new QVBoxLayout(&dialog);
    layout->addWidget(tabs);
    layout->addWidget(buttons);
    dialog.resize(520, 420);
    if (dialog.exec() != QDialog::Accepted)
        return;
    m_gridSize = QSize(x->value(), y->value());
    for (FormWindow *f : forms())
        f->setGrid(m_gridSize);
    m_gridAction->setChecked(show->isChecked());
    m_snapAction->setChecked(snap->isChecked());
    QStringList templatePaths;
    for (int i = 0; i < pathList->count(); ++i)
        templatePaths << pathList->item(i)->text();
    store.setValue(QStringLiteral("templatePaths"), templatePaths);
    store.setValue(QStringLiteral("toolFontEnabled"), fontGroup->isChecked());
    store.setValue(QStringLiteral("toolFontFamily"), family->currentFont().family());
    store.setValue(QStringLiteral("toolFontStyle"), style->currentText());
    store.setValue(QStringLiteral("toolFontSize"), size->value());
    applyToolWindowFont(this);
    saveSettings();
}

// The classes that the form promotes: add one for a base class and a header, remove the ones no widget uses.
void DesignerMainWindow::promotedWidgets() {
    FormWindow *form = m_current;
    if (!form)
        return;
    QDialog dialog(this);
    dialog.setWindowTitle(tr("Promoted Widgets"));
    auto *table = new QTableWidget(0, 4, &dialog);
    table->setHorizontalHeaderLabels({tr("Class"), tr("Extends"), tr("Header"), tr("Used")});
    table->horizontalHeader()->setStretchLastSection(true);
    table->verticalHeader()->hide();
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->setSelectionMode(QAbstractItemView::SingleSelection);
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    auto *add = new QPushButton(tr("&Add..."), &dialog);
    auto *remove = new QPushButton(tr("&Remove"), &dialog);
    auto *close = new QPushButton(tr("&Close"), &dialog);
    auto refresh = [table, remove, form] {
        table->setRowCount(0);
        for (const PromotedClass &p : form->promotedClassList()) {
            const int row = table->rowCount();
            table->insertRow(row);
            const QString header = p.global ? QLatin1Char('<') + p.header + QLatin1Char('>') : p.header;
            const QStringList cells{p.className, p.base, header, QString::number(p.users)};
            for (int col = 0; col < cells.size(); ++col)
                table->setItem(row, col, new QTableWidgetItem(cells.at(col)));
        }
        remove->setEnabled(false);
    };
    refresh();
    connect(table, &QTableWidget::itemSelectionChanged, &dialog, [table, remove] {
        const int row = table->currentRow();
        remove->setEnabled(row >= 0 && table->item(row, 3)->text() == QLatin1String("0"));
    });
    connect(add, &QPushButton::clicked, &dialog, [this, form, &dialog, refresh] {
        QDialog entry(&dialog);
        entry.setWindowTitle(tr("Add Promoted Class"));
        auto *base = new QComboBox(&entry);
        base->setEditable(false);
        base->addItems(m_widgetBox->classNames());
        auto *name = new QLineEdit(&entry);
        auto *header = new QLineEdit(&entry);
        auto *global = new QCheckBox(tr("&Global include"), &entry);
        auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &entry);
        connect(buttons, &QDialogButtonBox::accepted, &entry, &QDialog::accept);
        connect(buttons, &QDialogButtonBox::rejected, &entry, &QDialog::reject);
        auto *layout = new QFormLayout(&entry);
        layout->addRow(tr("Base class:"), base);
        layout->addRow(tr("Promoted class name:"), name);
        layout->addRow(tr("Header file:"), header);
        layout->addRow(global);
        layout->addRow(buttons);
        if (entry.exec() != QDialog::Accepted)
            return;
        if (!form->addPromotedClass(base->currentText(), name->text().trimmed(), header->text(), global->isChecked()))
            QMessageBox::warning(&dialog, tr("Promoted Widgets"),
                                 tr("The class name is not valid or is already used, or the header is empty."));
        refresh();
    });
    connect(remove, &QPushButton::clicked, &dialog, [table, form, refresh] {
        const int row = table->currentRow();
        if (row >= 0 && form->removePromotedClass(table->item(row, 0)->text()))
            refresh();
    });
    connect(close, &QPushButton::clicked, &dialog, &QDialog::accept);
    auto *buttons = new QHBoxLayout;
    buttons->addWidget(add);
    buttons->addWidget(remove);
    buttons->addStretch();
    buttons->addWidget(close);
    auto *layout = new QVBoxLayout(&dialog);
    layout->addWidget(table);
    layout->addLayout(buttons);
    dialog.resize(560, 320);
    dialog.exec();
}

void DesignerMainWindow::formSettings() {
    FormWindow *form = m_current;
    if (!form)
        return;
    const FormSettings now = form->formSettings();
    QDialog dialog(this);
    dialog.setWindowTitle(tr("Form Settings"));
    auto *author = new QLineEdit(now.author, &dialog);
    auto *comment = new QPlainTextEdit(now.comment, &dialog);
    comment->setMaximumHeight(60);
    auto *exportMacro = new QLineEdit(now.exportMacro, &dialog);
    auto *pixmap = new QLineEdit(now.pixmapFunction, &dialog);
    auto *defaults = new QGroupBox(tr("Layout &Default"), &dialog);
    defaults->setCheckable(true);
    defaults->setChecked(now.layoutDefault);
    auto *margin = new QSpinBox(defaults);
    auto *spacing = new QSpinBox(defaults);
    for (QSpinBox *b : {margin, spacing})
        b->setRange(-1, 1000);
    margin->setValue(now.margin);
    spacing->setValue(now.spacing);
    auto *defaultsLayout = new QFormLayout(defaults);
    defaultsLayout->addRow(tr("&Margin:"), margin);
    defaultsLayout->addRow(tr("&Spacing:"), spacing);
    auto *functions = new QGroupBox(tr("&Layout Function"), &dialog);
    functions->setCheckable(true);
    functions->setChecked(now.layoutFunction);
    auto *marginFunction = new QLineEdit(now.marginFunction, functions);
    auto *spacingFunction = new QLineEdit(now.spacingFunction, functions);
    auto *functionsLayout = new QFormLayout(functions);
    functionsLayout->addRow(tr("Margin function:"), marginFunction);
    functionsLayout->addRow(tr("Spacing function:"), spacingFunction);
    auto *includes = new QPlainTextEdit(now.includes.join(QLatin1Char('\n')), &dialog);
    includes->setMaximumHeight(80);
    auto *idBased = new QCheckBox(tr("Use &ids to look up translations"), &dialog);
    idBased->setChecked(now.idBasedTranslation);
    auto *connectByName = new QCheckBox(tr("Call connectSlotsByName() in the generated code"), &dialog);
    connectByName->setChecked(now.connectSlotsByName);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    auto *layout = new QFormLayout(&dialog);
    layout->addRow(tr("&Author:"), author);
    layout->addRow(tr("&Comment:"), comment);
    layout->addRow(tr("&Export macro:"), exportMacro);
    layout->addRow(tr("&Pixmap function:"), pixmap);
    layout->addRow(defaults);
    layout->addRow(functions);
    layout->addRow(tr("&Include hints (one a line, <name> for a global header):"), includes);
    layout->addRow(idBased);
    layout->addRow(connectByName);
    layout->addRow(buttons);
    if (dialog.exec() != QDialog::Accepted)
        return;
    FormSettings next;
    next.idBasedTranslation = idBased->isChecked();
    next.connectSlotsByName = connectByName->isChecked();
    next.author = author->text();
    next.comment = comment->toPlainText();
    next.exportMacro = exportMacro->text();
    next.pixmapFunction = pixmap->text();
    next.layoutDefault = defaults->isChecked();
    next.margin = margin->value();
    next.spacing = spacing->value();
    next.layoutFunction = functions->isChecked();
    next.marginFunction = marginFunction->text();
    next.spacingFunction = spacingFunction->text();
    next.includes = includes->toPlainText().split(QLatin1Char('\n'), Qt::SkipEmptyParts);
    for (QString &h : next.includes)
        h = h.trimmed();
    form->setFormSettings(next);
}

void DesignerMainWindow::closeEvent(QCloseEvent *event) {
    if (closeAllForms()) {
        saveSettings();
        event->accept();
    } else
        event->ignore();
}

void DesignerMainWindow::formActivated(QMdiSubWindow *window) {
    FormWindow *f = formOf(window);
    m_current = f;
    m_undoGroup->setActiveStack(f ? f->commandHistory() : nullptr);
    m_inspector->setFormWindow(f);
    m_properties->setFormWindow(f);
    m_signalSlots->setFormWindow(f);
    m_actions->setFormWindow(f);
    m_resources->setFormWindow(f);
    if (f)
        connect(f, &FormWindow::editModeChanged, this, &DesignerMainWindow::updateActions, Qt::UniqueConnection);
    updateActions();
}

void DesignerMainWindow::updateActions() {
    FormWindow *f = m_current;
    const bool have = f != nullptr;
    const bool selected = have && !f->selectedWidgets().isEmpty();
    for (QAction *a : {m_saveAction, m_saveAsAction, m_closeAction, m_pasteAction, m_selectAllAction, m_previewAction})
        a->setEnabled(have);
    for (QAction *a : {m_cutAction, m_copyAction, m_deleteAction, m_raiseAction, m_lowerAction})
        a->setEnabled(selected);
    for (int i = 0; i < 4; ++i) {
        m_modeActions[i]->setEnabled(have);
        m_modeActions[i]->setChecked(have && static_cast<int>(f->editMode()) == i);
    }
    const bool layoutable = have && f->canLayOut();
    for (QAction *a : {m_layoutH, m_layoutV, m_layoutGrid, m_layoutForm})
        a->setEnabled(layoutable);
    // A splitter needs more than one widget.
    for (QAction *a : {m_splitterH, m_splitterV})
        a->setEnabled(have && f->selectedWidgets().size() > 1 && f->canLayOut());
    m_breakLayout->setEnabled(have && f->canBreakLayout());
    m_adjustSize->setEnabled(selected);
    m_simplifyGrid->setEnabled(have && f->canSimplifyGrid());
    setWindowModified(have && f->isDirty());
    setWindowTitle(
        have ? tr("Nt Designer - %1[*]").arg(f->mainContainer() ? f->mainContainer()->objectName() : QString())
             : tr("Nt Designer"));
}

void DesignerMainWindow::preview() {
    if (!m_current)
        return;
    QWidget *w = m_current->createPreview();
    if (!w) {
        QMessageBox::warning(this, tr("Preview"), tr("The form cannot be built."));
        return;
    }
    w->setAttribute(Qt::WA_DeleteOnClose);
    w->setWindowTitle(tr("%1 - [Preview]").arg(w->windowTitle()));
    w->show();
}

void DesignerMainWindow::insertFromBox(const QString &className) {
    FormWindow *f = m_current;
    if (!f)
        return;
    QWidget *target = f->currentWidget();
    while (target && !f->acceptsChildren(target))
        target = f->formParent(target);
    if (!target)
        target = f->mainContainer();
    if (!f->acceptsChildren(target)) {
        statusBar()->showMessage(tr("This form is laid out: widgets cannot be added by hand yet."), 4000);
        return;
    }
    f->insertWidget(className, target, QPoint(10, 10));
    f->setFocus();
}

void DesignerMainWindow::addRecent(const QString &fileName) {
    QStringList recent = settings().value(QStringLiteral("recentFiles")).toStringList();
    recent.removeAll(fileName);
    recent.prepend(fileName);
    while (recent.size() > 10)
        recent.removeLast();
    settings().setValue(QStringLiteral("recentFiles"), recent);
    updateRecent();
}

void DesignerMainWindow::updateRecent() {
    m_recentMenu->clear();
    for (const QString &f : settings().value(QStringLiteral("recentFiles")).toStringList())
        connect(m_recentMenu->addAction(f), &QAction::triggered, this, [this, f] { openFile(f); });
    m_recentMenu->setEnabled(!m_recentMenu->isEmpty());
}

void DesignerMainWindow::aboutPlugins() {
    QString text = tr("<h3>Plugins</h3>");
    const auto plugins = m_plugins->plugins();
    if (plugins.isEmpty())
        text += tr("<p>No custom widget plugins were found in: %1</p>")
                    .arg(PluginManager::defaultPaths().join(QLatin1String(", ")).toHtmlEscaped());
    else
        for (const PluginInfo &p : plugins)
            text += tr("<p><b>%1</b> (%2)<br>%3</p>")
                        .arg(p.className.toHtmlEscaped(), p.group.toHtmlEscaped(), p.fileName.toHtmlEscaped());
    for (const QString &e : m_plugins->errors())
        text += tr("<p><i>%1</i></p>").arg(e.toHtmlEscaped());
    QMessageBox::about(this, tr("About Plugins"), text);
}

// The Nt logo: a teal hexagon with the white letters, drawn at the device pixel ratio of the window.
static QPixmap ntLogo(int size, qreal ratio) {
    QPixmap pm(QSize(size, size) * ratio);
    pm.setDevicePixelRatio(ratio);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    const qreal k = size / 256.0;
    p.scale(k, k);
    const QColor teal(0x13, 0x97, 0x7f);
    p.setPen(QPen(teal, 24, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.setBrush(teal);
    p.drawPolygon(QPolygonF(
        {QPointF(128, 24), QPointF(218, 76), QPointF(218, 180), QPointF(128, 232), QPointF(38, 180), QPointF(38, 76)}));
    QFont f;
    f.setBold(true);
    f.setPixelSize(118);
    p.setFont(f);
    p.setPen(Qt::white);
    p.drawText(QRectF(0, 0, 256, 256), Qt::AlignCenter, QStringLiteral("Nt"));
    return pm;
}

void DesignerMainWindow::about() {
    QString version = QCoreApplication::applicationVersion();
    if (version.isEmpty())
        version = QString::fromLatin1(qVersion());
    QMessageBox box(this);
    box.setWindowTitle(tr("About Nt Designer"));
    box.setIconPixmap(ntLogo(96, devicePixelRatioF()));
    box.setText(tr("<h3>Nt Designer</h3><p>Version %1</p><p>A form editor for Qt Widgets Designer forms, built on "
                   "Nt.</p><p>MIT licensed.</p>")
                    .arg(version.toHtmlEscaped()));
    box.exec();
}
