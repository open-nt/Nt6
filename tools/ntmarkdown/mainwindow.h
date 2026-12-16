// MIT License - see LICENSE
//
// The window of ntmarkdown: a tab for each Markdown document, shown or as its source to edit, an outline of the
// current one's headings, and the files that were open, opened again at the next start.
#pragma once

#include <QtCore/qfilesystemwatcher.h>
#include <QtCore/qstringlist.h>
#include <QtWidgets/qmainwindow.h>

class QAction;
class QActionGroup;
class QDockWidget;
class QPlainTextEdit;
class QTabWidget;
class QTextBrowser;
class QTreeWidget;
class QTreeWidgetItem;

namespace NtMarkdownApp {

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(QWidget *parent = nullptr);

    // Opens `path` in a tab of its own, or shows the tab it is in; false if it cannot be read.
    bool openFile(const QString &path);
    // Opens the files of the last session; false if there were none.
    bool restoreSession();
    // Remembers the open files, the current one and the window's geometry, for restoreSession().
    void saveSession() const;
    // Whether the session is remembered when the window closes (not for a picture of the window).
    void setRemembersSession(bool remember) { m_remember = remember; }

    int documentCount() const;
    QStringList documents() const;
    QTextBrowser *currentView() const;
    QTreeWidget *outline() const { return m_outline; }
    // Shows the source of the current document to edit (true), or the document as it is drawn, with the edits.
    void setEditing(bool editing);
    bool isEditing() const;
    // The editor of the current document's source.
    QPlainTextEdit *currentEditor() const;
    // Writes the source of the current document to its file; false if it cannot be written.
    bool save();
    // Whether the source of the document in tab `index` has edits that are not saved.
    bool isModified(int index) const;
    // Makes the text larger (positive steps) or smaller, for every tab.
    void zoom(int steps);
    // The style of the application, a key of QStyleFactory, and remembers it.
    void setTheme(const QString &style);
    // Light, dark, or the desktop's (Qt::ColorScheme::Unknown), and remembers it.
    void setColorScheme(Qt::ColorScheme scheme);
    // The theme and the color scheme that were chosen last time.
    static void applySavedAppearance();

protected:
    void closeEvent(QCloseEvent *event) override;
    void dragEnterEvent(QDragEnterEvent *event) override;
    void dropEvent(QDropEvent *event) override;

private:
    void createActions();
    void open();
    void closeTab(int index);
    // Asks what to do with the edits of tab `index` that are not saved; false if the user cancels.
    bool maybeSave(int index);
    void updateTabText(int index);
    void reloadView(QTextBrowser *view);
    void fileChanged(const QString &path);
    void currentChanged();
    void updateOutline();
    void outlineClicked(QTreeWidgetItem *item);
    void showGuide();
    void about();
    QTextBrowser *viewAt(int index) const;
    QString pathOf(const QTextBrowser *view) const;
    void applyZoom(QTextBrowser *view) const;
    void reloadAll();
    void checkAppearance();
    void watch();

    QTabWidget *m_tabs = nullptr;
    QDockWidget *m_outlineDock = nullptr;
    QTreeWidget *m_outline = nullptr;
    QFileSystemWatcher m_watcher;
    QAction *m_back = nullptr;
    QAction *m_forward = nullptr;
    QAction *m_reload = nullptr;
    QAction *m_close = nullptr;
    QAction *m_edit = nullptr;
    QAction *m_save = nullptr;
    QActionGroup *m_themes = nullptr;
    QActionGroup *m_schemes = nullptr;
    int m_zoom = 0;
    bool m_remember = true;
};

} // namespace NtMarkdownApp
