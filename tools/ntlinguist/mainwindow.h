// MIT License - see LICENSE
//
// The main window of ntlinguist, laid out as Qt Linguist's: the Context dock on the left, Strings and Sources and
// Forms above the message editor, Phrases and guesses and Warnings under it, and Qt Linguist's menus, actions,
// shortcuts and tool bars.
#pragma once

#include "datamodel.h"

#include <QtWidgets/qmainwindow.h>

class QAction;
class QDockWidget;
class QLabel;
class QMenu;
class QSortFilterProxyModel;
class QToolBar;
class QTreeView;

namespace NtLinguistApp {

class ContextModel;
class MessageEditor;
class MessageModel;

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow() override;

    // Opens the TS files; reports what cannot be read. Returns true if all were opened.
    bool openFiles(const QStringList &files, bool readOnly = false);

    MultiDataModel *dataModel() const { return m_data; }
    MessageEditor *messageEditor() const { return m_editor; }
    QTreeView *contextView() const { return m_contextView; }
    QTreeView *messageView() const { return m_messageView; }
    // The current message: its context and index, -1 if none.
    int currentContext() const;
    int currentMessage() const;
    // Makes `message` of `context` the current message.
    void setCurrentMessage(int context, int message);

    // The actions, by their object names in Qt Linguist ("actionDone").
    QAction *action(const QString &name) const;

    bool saveAll();
    // Saves the file of the current language (`model`, -1 for the current).
    bool save(int model = -1);

protected:
    void closeEvent(QCloseEvent *event) override;

private:
    void createActions();
    void createMenus();
    void createToolBars();
    void createDocks();
    void updateActions();
    void updateTitle();
    void updateCounter();
    void contextChanged();
    void messageChanged();
    int currentModel() const;
    // Asks whether to save the modified files; false if the user cancels.
    bool maybeSave();

    void open(bool readOnly);
    void saveAs();
    void release(int model, const QString &fileName = QString());
    void releaseAll();
    void releaseAs();
    void closeCurrent();
    void closeAll();
    void updateRecentFiles();
    void addRecentFile(const QString &fileName);

    // Moves to the next (or previous) message, or the next unfinished one, wrapping around at the ends.
    void move(bool forward, bool unfinishedOnly);
    QList<int> messageOrder(int context) const;
    void done(bool andNext);
    void copyFromSource();

    MultiDataModel *m_data;
    ContextModel *m_contextModel;
    MessageModel *m_messageModel;
    QSortFilterProxyModel *m_contextProxy;
    QSortFilterProxyModel *m_messageProxy;
    QTreeView *m_contextView = nullptr;
    QTreeView *m_messageView = nullptr;
    MessageEditor *m_editor;
    QLabel *m_counter = nullptr;
    QLabel *m_modified = nullptr;
    QMenu *m_recentMenu = nullptr;
    QList<QToolBar *> m_toolBars;
    QList<QDockWidget *> m_docks;
};

} // namespace NtLinguistApp
