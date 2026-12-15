// MIT License - see LICENSE
#pragma once

#include <QtCore/qpointer.h>
#include <QtCore/qfilesystemwatcher.h>
#include <QtCore/qhash.h>
#include <QtWidgets/qmainwindow.h>

#include <functional>

class QAction;
class QMdiArea;
class QMdiSubWindow;
class QMenu;
class QUndoGroup;
class QDesignerFormEditorInterface;

namespace QtDesignerPrivate {
class FormWindow;
class ObjectInspector;
class PropertyEditor;
class SignalSlotEditor;
class ActionEditor;
class ResourceBrowser;
class WidgetBox;
class PluginManager;
} // namespace QtDesignerPrivate

// The main window of ntdesigner: the form windows in an MDI area and the docks around them.
class DesignerMainWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit DesignerMainWindow(QWidget *parent = nullptr);
    ~DesignerMainWindow() override;

    // Opens a form from a file, or activates its window if it is open. Returns the window, or null with a message.
    QtDesignerPrivate::FormWindow *openFile(const QString &fileName);
    QtDesignerPrivate::FormWindow *newForm(const QString &contents);
    QtDesignerPrivate::FormWindow *currentForm() const;
    QList<QtDesignerPrivate::FormWindow *> forms() const;
    QtDesignerPrivate::WidgetBox *widgetBox() const { return m_widgetBox; }
    QtDesignerPrivate::ObjectInspector *objectInspector() const { return m_inspector; }
    QtDesignerPrivate::PropertyEditor *propertyEditor() const { return m_properties; }
    QtDesignerPrivate::SignalSlotEditor *signalSlotEditor() const { return m_signalSlots; }
    QtDesignerPrivate::ActionEditor *actionEditor() const { return m_actions; }
    // A form whose file was changed by another program is offered a reload (the prompt gets the file name and
    // whether the form has unsaved changes, and returns true to reload). Nothing happens if the file holds what the
    // form holds, as after a save. Called when the file system watcher reports the file; public for tests.
    void setReloadPrompt(std::function<bool(const QString &, bool)> prompt) { m_reloadPrompt = std::move(prompt); }
    bool reloadIfChanged(const QString &fileName);
    // Forms with unsaved changes are written to a backup folder every half minute and the backups are removed when
    // the form is saved or closed, so after a crash they are what is left: restoreBackups() opens them as forms with
    // unsaved changes (under the name of the file they came from) and returns how many. Backups of another program
    // that is still running are left alone.
    void setBackupDirectory(const QString &directory) { m_backupDir = directory; }
    QString backupDirectory() const;
    void writeBackups();
    int restoreBackups();
    // The dialog of templates; true if a form was made or opened.
    bool showNewFormDialog();
    // Closes every form window, asking about those with changes. Returns false if the user cancelled.
    bool closeAllForms();
    // Settings > Additional Fonts: font files loaded into the application's font database, so that forms can use
    // their families. The list is kept in the settings and loaded again at the next start. addAdditionalFont()
    // returns false if the file is listed already or holds no font.
    QStringList additionalFontFiles() const;
    QStringList additionalFontFamilies(const QString &fileName) const;
    bool addAdditionalFont(const QString &fileName);
    void removeAdditionalFont(const QString &fileName);
    void removeAllAdditionalFonts();

protected:
    void closeEvent(QCloseEvent *event) override;
    void changeEvent(QEvent *event) override;

private:
    void watchFile(const QString &fileName);
    void createActions();
    void applyActionIcons();
    void createMenus();
    void createDocks();
    void formActivated(QMdiSubWindow *window);
    void addForm(QtDesignerPrivate::FormWindow *form);
    void newFormFromDialog();
    void openDialog();
    bool save(QtDesignerPrivate::FormWindow *form);
    bool saveAs(QtDesignerPrivate::FormWindow *form);
    bool maybeSave(QtDesignerPrivate::FormWindow *form);
    void preview();
    void addRecent(const QString &fileName);
    void updateRecent();
    void updateActions();
    void about();
    void preferences();
    void additionalFonts();
    void loadAdditionalFonts();
    void saveAdditionalFonts();
    void formSettings();
    void promotedWidgets();
    void loadSettings();
    void saveSettings();
    void aboutPlugins();
    void insertFromBox(const QString &className);
    void updateTitle(QMdiSubWindow *window);

    friend class FormSubWindow;
    QMdiArea *m_area;
    QUndoGroup *m_undoGroup;
    QtDesignerPrivate::WidgetBox *m_widgetBox = nullptr;
    QDesignerFormEditorInterface *m_core = nullptr;
    QtDesignerPrivate::PluginManager *m_plugins = nullptr;
    QtDesignerPrivate::ObjectInspector *m_inspector = nullptr;
    QtDesignerPrivate::PropertyEditor *m_properties = nullptr;
    QtDesignerPrivate::SignalSlotEditor *m_signalSlots = nullptr;
    QtDesignerPrivate::ActionEditor *m_actions = nullptr;
    QtDesignerPrivate::ResourceBrowser *m_resources = nullptr;
    QMenu *m_recentMenu = nullptr;
    QPointer<QtDesignerPrivate::FormWindow> m_current;
    QAction *m_newAction, *m_openAction, *m_saveAction, *m_saveAsAction, *m_closeAction, *m_quitAction;
    QAction *m_undoAction, *m_redoAction, *m_cutAction, *m_copyAction, *m_pasteAction, *m_deleteAction,
        *m_selectAllAction;
    QAction *m_modeActions[4] = {};
    QAction *m_previewAction, *m_raiseAction, *m_lowerAction, *m_gridAction, *m_snapAction;
    QAction *m_layoutH, *m_layoutV, *m_splitterH, *m_splitterV, *m_layoutGrid, *m_layoutForm, *m_breakLayout,
        *m_adjustSize, *m_simplifyGrid;
    QAction *m_cascadeAction, *m_tileAction, *m_aboutAction, *m_aboutPluginsAction, *m_preferencesAction,
        *m_formSettingsAction, *m_promotedAction, *m_fontsAction;
    QList<QPair<QString, int>> m_appFonts; // file, font database id
    QSize m_gridSize = QSize(10, 10);
    QFileSystemWatcher *m_watcher = nullptr;
    QString m_backupDir;
    QHash<QtDesignerPrivate::FormWindow *, QString> m_backupIds;
    int m_backupCounter = 0;
    std::function<bool(const QString &, bool)> m_reloadPrompt;
};
