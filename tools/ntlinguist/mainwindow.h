// MIT License - see LICENSE
//
// The main window of ntlinguist, laid out as Qt Linguist's: the Context dock on the left, Strings and Sources and
// Forms above the message editor, Phrases and guesses and Warnings under it, and Qt Linguist's menus, actions,
// shortcuts and tool bars.
#pragma once

#include "datamodel.h"
#include "finddialog.h"

#include <QtGui/qicon.h>
#include <QtWidgets/qmainwindow.h>

#include <memory>

class QAction;
class QDockWidget;
class QLabel;
class QListWidget;
class QMenu;
class QPrinter;
class QSortFilterProxyModel;
class QStackedWidget;
class QStandardItemModel;
class QToolBar;
class QTreeView;

namespace NtLinguistApp {

class BatchTranslationDialog;
class ContextModel;
class MessageEditor;
class MessageModel;
class PhraseBook;
class FormPreviewView;
class SourceCodeView;
class StatisticsDialog;

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow() override;

    // Opens the TS files; reports what cannot be read. Returns true if all were opened.
    bool openFiles(const QStringList &files, bool readOnly = false);
    // The icon of Nt Linguist (assets/linguist-icons/ntlinguist.svg), drawn at the sizes desktops ask for.
    static QIcon applicationIcon();

    MultiDataModel *dataModel() const { return m_data; }
    MessageEditor *messageEditor() const { return m_editor; }
    QTreeView *contextView() const { return m_contextView; }
    QTreeView *messageView() const { return m_messageView; }
    // The Warnings dock's list: the warnings of the current message, each file's prefixed with its language's name
    // when more than one is open.
    QListWidget *warningsView() const { return m_warnings; }
    // The Sources and Forms dock's source view: the file of the current message's first location.
    SourceCodeView *sourceView() const { return m_sourceView; }
    // Its form preview, which shows instead for a message from a .ui file.
    FormPreviewView *formView() const { return m_formView; }
    // The Phrases and guesses dock's view: Source phrase, Translation and Definition ("Guess from 'Editor' (Ctrl+1)").
    QTreeView *phraseView() const { return m_phrases; }
    // Puts guess `index` (from 0) in the current translation, as Ctrl+1 and the following do.
    void useGuess(int index);
    // Puts row `row` of the Phrases and guesses dock in the current translation, as a double click does: a phrase's
    // translation, or a guess.
    void usePhraseRow(int row);

    // The open phrase books, in the order they were opened.
    const QList<PhraseBook *> &phraseBooks() const { return m_phraseBooks; }
    // Opens the phrase book `fileName`; reports what cannot be read. Returns the book, or nullptr.
    PhraseBook *openPhraseBook(const QString &fileName);
    // Closes `book`, asking whether to save it if it is modified; false if the user cancels.
    bool closePhraseBook(PhraseBook *book);
    // Adds the current message, its source text and translation, to `book`.
    void addToPhraseBook(PhraseBook *book);
    // The current message: its context and index, -1 if none.
    int currentContext() const;
    int currentMessage() const;
    // Makes `message` of `context` the current message.
    void setCurrentMessage(int context, int message);

    // The Find and Search And Translate dialogs (made when first asked for).
    FindDialog *findDialog();
    TranslateDialog *translateDialog();
    // Finds the next (or previous) message after the current one that has what the Find dialog last looked for,
    // wrapping around ("Search wrapped." in the status bar); says so if there is none. Returns true if one was found.
    bool find(bool forward);
    // Search And Translate on the current file: the next message whose source text is the one asked for (asking to
    // start over at the end), giving it the translation; or all of them.
    bool translateFindNext();
    void translateCurrent();
    int translateAll();

    // The Batch Translation dialog (made when first asked for), and its Run on the current file: each message whose
    // source text is a phrase's, exactly, gets the phrase's translation, from the first book on in the dialog's order.
    // Returns how many were translated.
    BatchTranslationDialog *batchTranslationDialog();
    int batchTranslate();

    // The Statistics dialog (made when first asked for); it follows the files while it is open.
    StatisticsDialog *statisticsDialog();

    // File > Print and Phrases > Print Phrase Book: ask with the print dialog, then print the current file's messages or
    // `book`'s phrases ("Printing completed", or "Printing aborted", in the status bar). printMessages() and
    // printPhraseBook() print on `printer` without asking; they return false if it cannot be painted on.
    void print();
    void printPhraseBook(PhraseBook *book);
    bool printMessages(QPrinter *printer);
    bool printPhraseBook(PhraseBook *book, QPrinter *printer);
    // The printer the print dialog sets up; it keeps its settings between printouts.
    QPrinter *printer();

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
    // Files opened together are one entry of File > Recently Opened Files.
    void addRecentFiles(const QStringList &files);
    static QList<QStringList> recentFiles();
    static QString recentFileName(const QString &fileName);
    static QString recentGroupName(const QStringList &files);
    // The settings, under the keys Linguist uses, in a group named after the version.
    static QString settingsKey(const char *key);
    void readSettings();
    void writeSettings();

    // Moves to the next (or previous) message, or the next unfinished one, wrapping around at the ends.
    void move(bool forward, bool unfinishedOnly);
    QList<int> messageOrder(int context) const;
    // Every message in the order of the views, the obsolete ones only `withObsolete`.
    QList<std::pair<int, int>> viewOrder(bool withObsolete) const;
    bool findMatches(int context, int message, const FindOptions &options) const;
    bool translateMatches(int context, int message) const;
    void applyTranslation(int context, int message);
    void done(bool andNext);
    void copyFromSource();
    void updateChecks();
    void updateWarnings();
    void updateGuesses();
    void newPhraseBook();
    void openPhraseBookDialog();
    void editPhraseBook(PhraseBook *book);
    void addToPhraseBook();
    // Asks whether to save each modified phrase book; false if the user cancels.
    bool maybeSavePhraseBooks();
    void phraseBooksChanged();
    void translationFileSettings();

    MultiDataModel *m_data;
    ContextModel *m_contextModel;
    MessageModel *m_messageModel;
    QSortFilterProxyModel *m_contextProxy;
    QSortFilterProxyModel *m_messageProxy;
    QTreeView *m_contextView = nullptr;
    QTreeView *m_messageView = nullptr;
    QListWidget *m_warnings = nullptr;
    QTreeView *m_phrases = nullptr;
    QStandardItemModel *m_phraseModel = nullptr;
    QList<MultiDataModel::Guess> m_guesses;
    QList<Phrase> m_phraseRows; // the phrases the dock lists, above the guesses
    QList<PhraseBook *> m_phraseBooks;
    FindDialog *m_findDialog = nullptr;
    FindOptions m_findOptions; // what was last looked for
    TranslateDialog *m_translateDialog = nullptr;
    BatchTranslationDialog *m_batchDialog = nullptr;
    StatisticsDialog *m_statisticsDialog = nullptr;
    void updateStatistics();
    std::pair<int, int> m_translateAt{-1, -1}; // the message Search And Translate found last
    QMenu *m_closeBookMenu = nullptr;
    QMenu *m_editBookMenu = nullptr;
    QMenu *m_printBookMenu = nullptr;
    QStackedWidget *m_sources = nullptr;
    SourceCodeView *m_sourceView = nullptr;
    FormPreviewView *m_formView = nullptr;
    bool m_formStale = true; // a translation changed since the form was loaded
    int m_formModel = -1;    // the file whose translations the form shows
    void updateSource();
    std::unique_ptr<QPrinter> m_printer;
    int m_guessLimit = kDefaultGuesses;
    static constexpr int kDefaultGuesses = 5; // also the fewest; Show more and Show fewer step by 5
    static constexpr int kGuessStep = 5;
    MessageEditor *m_editor;
    QLabel *m_counter = nullptr;
    QLabel *m_modified = nullptr;
    QMenu *m_recentMenu = nullptr;
    QList<QToolBar *> m_toolBars;
    QList<QDockWidget *> m_docks;
};

} // namespace NtLinguistApp
