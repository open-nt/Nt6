// MIT License - see LICENSE
#include "mainwindow.h"

#include "batchtranslationdialog.h"
#include "messageeditor.h"
#include "messagemodel.h"
#include "phrasebook.h"
#include "phrasebookbox.h"
#include "printout.h"
#include "sourcecodeview.h"
#include "formpreviewview.h"
#include "statisticsdialog.h"
#include "translationsettingsdialog.h"

#include <QIconFont>
#include <QtCore/qdir.h>
#include <QtCore/qfile.h>
#include <QtCore/qfileinfo.h>
#include <QtCore/qsettings.h>
#include <QtCore/qsortfilterproxymodel.h>
#include <QtCore/qurl.h>
#include <QtGui/qaction.h>
#include <QtGui/qdesktopservices.h>
#include <QtGui/qevent.h>
#include <QtGui/qfont.h>
#include <QtGui/qpainter.h>
#include <QtGui/qpolygon.h>
#include <QtGui/qstandarditemmodel.h>
#include <QtPrintSupport/qprintdialog.h>
#include <QtPrintSupport/qprinter.h>
#include <QtSvg/qsvgrenderer.h>
#include <QtWidgets/qapplication.h>
#include <QtWidgets/qdockwidget.h>
#include <QtWidgets/qfiledialog.h>
#include <QtWidgets/qheaderview.h>
#include <QtWidgets/qinputdialog.h>
#include <QtWidgets/qlabel.h>
#include <QtWidgets/qlineedit.h>
#include <QtWidgets/qlistwidget.h>
#include <QtWidgets/qmenu.h>
#include <QtWidgets/qmenubar.h>
#include <QtWidgets/qmessagebox.h>
#include <QtWidgets/qstackedwidget.h>
#include <QtWidgets/qstatusbar.h>
#include <QtWidgets/qstyleditemdelegate.h>
#include <QtWidgets/qtoolbar.h>
#include <QtWidgets/qtreeview.h>
#include <QtWidgets/qwhatsthis.h>

#include <algorithm>

namespace NtLinguistApp {

namespace {

const char *const kTitle = "Nt Linguist";
const char *const kPhraseBookFilter = "Qt phrase books (*.qph)\nAll files (*)";
constexpr int kMaxRecentFiles = 10;
constexpr const char *kManualUrl = "https://open-nt.github.io/Nt6/ntlinguist.html";

// Paints the language columns in their tints, darker on alternate rows, under the state icon.
class TintDelegate : public QStyledItemDelegate {
public:
    TintDelegate(const MultiDataModel *data, QObject *parent) : QStyledItemDelegate(parent), m_data(data) {}

    void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override {
        // The state columns of two or more files are tinted like the files' boxes in the editor; one file's is not.
        if (m_data->modelCount() > 1 && index.column() < m_data->modelCount() &&
            !(option.state & QStyle::State_Selected)) {
            QColor tint = languageTint(index.column());
            if (option.features & QStyleOptionViewItem::Alternate)
                tint = tint.darker(108);
            painter->fillRect(option.rect, tint);
        }
        QStyleOptionViewItem o = option;
        o.decorationAlignment = Qt::AlignCenter;
        QStyledItemDelegate::paint(painter, o, index);
    }

private:
    const MultiDataModel *m_data;
};

// Sorts by the state (language columns), by count (Items, Index) or by text.
class SortProxy : public QSortFilterProxyModel {
public:
    SortProxy(int textColumn, QObject *parent) : QSortFilterProxyModel(parent), m_textColumn(textColumn) {}
    void setTextColumn(int column) { m_textColumn = column; }

protected:
    bool lessThan(const QModelIndex &left, const QModelIndex &right) const override {
        if (left.column() == m_textColumn)
            return QString::localeAwareCompare(left.data().toString(), right.data().toString()) < 0;
        return left.data(Qt::UserRole).toInt() < right.data(Qt::UserRole).toInt();
    }

private:
    int m_textColumn;
};

QIcon themeIcon(const char *name) {
    const QString n = QString::fromLatin1(name);
    return QIconFont::hasIcon(n) ? QIconFont::icon(n, QApplication::palette().color(QPalette::WindowText)) : QIcon();
}

// The drawn icon of assets/linguist-icons for the action `name` ("actionOpen" has Open.svg), at the sizes of a tool
// bar and a menu, faint when disabled; null if there is none.
QIcon drawnIcon(const QString &name) {
    const QString file = QStringLiteral(":/nt/linguist-icons/") + name.mid(6) + QStringLiteral(".svg");
    if (!name.startsWith(QLatin1String("action")) || !QFile::exists(file))
        return QIcon();
    QSvgRenderer renderer(file);
    if (!renderer.isValid())
        return QIcon();
    QIcon icon;
    // One pixmap for each size in pixels, so that a tool bar of 24 and a screen of ratio 2 both find theirs.
    for (int extent : {16, 20, 24, 32, 40, 48, 64, 96, 128}) {
        QPixmap pixmap(extent, extent);
        pixmap.fill(Qt::transparent);
        QPainter painter(&pixmap);
        painter.setRenderHint(QPainter::Antialiasing);
        renderer.render(&painter, QRectF(0, 0, extent, extent));
        painter.end();
        icon.addPixmap(pixmap);
        QPixmap faint(pixmap.size());
        faint.fill(Qt::transparent);
        QPainter dim(&faint);
        dim.setOpacity(0.35);
        dim.drawPixmap(0, 0, pixmap);
        dim.end();
        icon.addPixmap(faint, QIcon::Disabled);
    }
    return icon;
}

} // namespace

// The application icon, assets/linguist-icons/ntlinguist.svg, at the sizes of a title bar, a task bar and a launcher.
QIcon MainWindow::applicationIcon() {
    QSvgRenderer renderer(QStringLiteral(":/nt/linguist-icons/ntlinguist.svg"));
    QIcon icon;
    if (!renderer.isValid())
        return icon;
    for (int extent : {16, 22, 24, 32, 48, 64, 128, 256}) {
        QPixmap pixmap(extent, extent);
        pixmap.fill(Qt::transparent);
        QPainter painter(&pixmap);
        painter.setRenderHint(QPainter::Antialiasing);
        renderer.render(&painter, QRectF(0, 0, extent, extent));
        painter.end();
        icon.addPixmap(pixmap);
    }
    return icon;
}

namespace {

// The Nt logo, as Nt Designer's About box shows it: a teal hexagon with the white letters.
QPixmap ntLogo(int size, qreal ratio) {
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

QTreeView *makeView(QWidget *parent) {
    auto *view = new QTreeView(parent);
    view->setRootIsDecorated(false);
    view->setItemsExpandable(false);
    view->setUniformRowHeights(true);
    view->setAlternatingRowColors(true);
    view->setSortingEnabled(true);
    view->setSelectionBehavior(QAbstractItemView::SelectRows);
    view->setSelectionMode(QAbstractItemView::SingleSelection);
    view->header()->setSortIndicatorShown(false);
    view->header()->setStretchLastSection(false);
    view->setEditTriggers(QAbstractItemView::NoEditTriggers);
    return view;
}

} // namespace

MainWindow::MainWindow(QWidget *parent) : QMainWindow(parent), m_data(new MultiDataModel(this)) {
    setObjectName(QStringLiteral("MainWindow"));
    setWindowIcon(applicationIcon());
    m_contextModel = new ContextModel(m_data, this);
    m_messageModel = new MessageModel(m_data, this);
    m_contextProxy = new SortProxy(0, this);
    m_contextProxy->setSourceModel(m_contextModel);
    m_messageProxy = new SortProxy(0, this);
    m_messageProxy->setSourceModel(m_messageModel);
    m_editor = new MessageEditor(m_data, this);
    setCentralWidget(m_editor);
    centralWidget()->setObjectName(QStringLiteral("centralwidget"));

    createActions();
    createMenus();
    createToolBars();
    createDocks();
    m_counter = new QLabel(this);
    m_modified = new QLabel(QStringLiteral(" MOD "), this);
    m_modified->hide();
    statusBar()->addPermanentWidget(m_modified);
    statusBar()->addPermanentWidget(m_counter);
    statusBar()->setObjectName(QStringLiteral("statusbar"));
    menuBar()->setObjectName(QStringLiteral("menubar"));

    connect(m_data, &MultiDataModel::modelsChanged, this, [this] {
        const int column = m_data->modelCount();
        static_cast<SortProxy *>(m_contextProxy)->setTextColumn(column);
        static_cast<SortProxy *>(m_messageProxy)->setTextColumn(column);
        for (QTreeView *v : {m_contextView, m_messageView}) {
            for (int i = 0; i < column; ++i) {
                v->header()->setSectionResizeMode(i, QHeaderView::Fixed);
                v->header()->resizeSection(i, 38);
            }
            v->header()->setSectionResizeMode(column, QHeaderView::Stretch);
        }
        // Only the last column, the index, is hidden; the column it was in before this file is a language now.
        for (int i = 0; i < m_messageProxy->columnCount(); ++i)
            m_messageView->setColumnHidden(i, i == column + 1);
        m_contextView->header()->setSectionResizeMode(column + 1, QHeaderView::ResizeToContents);
        if (m_data->modelCount() && m_contextProxy->rowCount())
            m_contextView->setCurrentIndex(m_contextProxy->index(0, column));
        updateTitle();
        updateCounter();
        updateActions();
    });
    connect(m_data, &MultiDataModel::messageChanged, this, [this](int context, int message) {
        updateCounter();
        if (context == m_messageModel->context() && message == currentMessage())
            updateWarnings();
    });
    connect(m_data, &MultiDataModel::checksChanged, this, &MainWindow::updateWarnings);
    // A changed translation shows in the form preview, which loads its form again.
    connect(m_data, &MultiDataModel::messageChanged, this, [this] {
        m_formStale = true;
        if (m_sources->currentWidget() == m_formView)
            updateSource();
    });
    connect(m_data, &MultiDataModel::modelsChanged, this, [this] { m_formStale = true; });
    connect(m_data, &MultiDataModel::modifiedChanged, this, [this] {
        updateTitle();
        updateActions();
    });
    connect(m_editor, &MessageEditor::editorChanged, this, &MainWindow::updateActions);
    connect(m_editor, &MessageEditor::currentModelChanged, this, &MainWindow::updateActions);
    connect(m_editor, &MessageEditor::currentModelChanged, this, &MainWindow::updateGuesses);
    connect(m_editor, &MessageEditor::currentModelChanged, this, &MainWindow::updateSource);
    connect(qApp, &QApplication::focusChanged, this, [this] { updateActions(); });

    readSettings();
    updateRecentFiles();
    updateTitle();
    updateCounter();
    updateActions();
}

MainWindow::~MainWindow() = default;

QPrinter *MainWindow::printer() {
    if (!m_printer)
        m_printer = std::make_unique<QPrinter>();
    return m_printer.get();
}

bool MainWindow::printMessages(QPrinter *printer) {
    const int model = currentModel();
    if (model < 0)
        return false;
    // The header names the file without its folder, as Qt Linguist's does.
    const QString title = QFileInfo(m_data->model(model)->fileName()).fileName();
    printer->setDocName(title);
    return paintPages(printer, title, [this, model](PrintLayout *layout) { layoutMessages(layout, *m_data, model); });
}

bool MainWindow::printPhraseBook(PhraseBook *book, QPrinter *printer) {
    printer->setDocName(book->fileName());
    return paintPages(printer, book->fileName(), [book](PrintLayout *layout) { layoutPhraseBook(layout, *book); });
}

void MainWindow::print() {
    if (currentModel() < 0)
        return;
    QPrintDialog dialog(printer(), this);
    const bool printed = dialog.exec() == QDialog::Accepted && printMessages(printer());
    statusBar()->showMessage(printed ? tr("Printing completed") : tr("Printing aborted"), 2000);
}

void MainWindow::printPhraseBook(PhraseBook *book) {
    QPrintDialog dialog(printer(), this);
    const bool printed = dialog.exec() == QDialog::Accepted && printPhraseBook(book, printer());
    statusBar()->showMessage(printed ? tr("Printing completed") : tr("Printing aborted"), 2000);
}

void MainWindow::createActions() {
    struct Def {
        const char *name;
        const char *text;
        const char *keys; // separated by '|'
        const char *icon;
        const char *tip;
    };
    // The actions of Qt Linguist, with its texts, shortcuts and object names.
    static const Def defs[] = {
        {"actionOpen", "&Open...", "Ctrl+O", "folder-open", nullptr},
        {"actionOpenAux", "Open Read-O&nly...", nullptr, "folder-open", nullptr},
        {"actionSaveAll", "&Save All", "Ctrl+S", "document-save", nullptr},
        {"actionSave", "Save", nullptr, "document-save", nullptr},
        {"actionSaveAs", "Save &As...", nullptr, nullptr, nullptr},
        {"actionReleaseAll", "&Release All", nullptr, nullptr, nullptr},
        {"actionRelease", "Release", nullptr, nullptr, nullptr},
        {"actionReleaseAs", "Release As...", nullptr, nullptr, nullptr},
        {"actionPrint", "&Print...", "Ctrl+P", "document-print", nullptr},
        {"actionCloseAll", "&Close All", "Ctrl+W", nullptr, nullptr},
        {"actionClose", "Close", nullptr, nullptr, nullptr},
        {"actionExit", "E&xit", "Ctrl+Q", nullptr, nullptr},
        {"actionUndo", "&Undo", "Ctrl+Z", "edit-undo", nullptr},
        {"actionRedo", "&Redo", "Ctrl+Y", "edit-redo", nullptr},
        {"actionCut", "Cu&t", "Ctrl+X", "edit-cut", nullptr},
        {"actionCopy", "&Copy", "Ctrl+C", "edit-copy", nullptr},
        {"actionPaste", "&Paste", "Ctrl+V", "edit-paste", nullptr},
        {"actionSelectAll", "Select &All", "Ctrl+A", nullptr, nullptr},
        {"actionFind", "&Find...", "Ctrl+F", "edit-find", nullptr},
        {"actionFindPrev", "Find P&revious", "Shift+F3", nullptr, nullptr},
        {"actionFindNext", "Find &Next", "F3", nullptr, nullptr},
        {"actionSearchAndTranslate", "&Search And Translate...", nullptr, nullptr, nullptr},
        {"actionBatchTranslation", "&Batch Translation...", nullptr, nullptr, nullptr},
        {"actionTranslationFileSettings", "Translation File &Settings...", nullptr, nullptr, nullptr},
        {"actionPrevUnfinished", "&Prev Unfinished", "Ctrl+K", "go-previous", "Previous unfinished item"},
        {"actionNextUnfinished", "&Next Unfinished", "Ctrl+J", "go-next", "Next unfinished item"},
        {"actionPrev", "P&rev", "Ctrl+Shift+K", "go-up", "Move to previous item"},
        {"actionNext", "Ne&xt", "Ctrl+Shift+J", "go-down", "Next item"},
        {"actionDone", "D&one", "Alt+Return|Alt+Enter", "object-select", "Mark item as done"},
        {"actionDoneAndNext", "&Done and Next", "Ctrl+Return|Ctrl+Enter", "check-double",
         "Mark item as done and move to the next unfinished item"},
        {"actionBeginFromSource", "Copy from source text", "Ctrl+B", nullptr, nullptr},
        {"actionAccelerators", "&Accelerators", nullptr, "input-keyboard",
         "Toggles the validity check of accelerators"},
        {"actionSurroundingWhitespace", "Surrounding &Whitespace", nullptr, "format-justify-center",
         "Toggles the validity check of surrounding whitespace."},
        {"actionEndingPunctuation", "&Ending Punctuation", nullptr, "text-x-generic",
         "Toggles the validity check of ending punctuation"},
        {"actionPhraseMatches", "&Phrase matches", nullptr, "swatchbook",
         "Toggles checking that phrase suggestions are used"},
        {"actionPlaceMarkerMatches", "Place &Marker Matches", nullptr, "percent",
         "Toggles the validity check of place markers"},
        {"actionNewPhraseBook", "&New Phrase Book...", "Ctrl+N", nullptr, nullptr},
        {"actionOpenPhraseBook", "&Open Phrase Book...", "Ctrl+H", "book", nullptr},
        {"actionAddToPhraseBook", "&Add to Phrase Book", "Ctrl+T", nullptr, nullptr},
        {"actionResetSorting", "&Reset Sorting", nullptr, nullptr, nullptr},
        {"actionDisplayGuesses", "&Display guesses", nullptr, nullptr, nullptr},
        {"actionQmlPreview", "&QML preview", nullptr, nullptr, nullptr},
        {"actionLengthVariants", "Length Variants", nullptr, nullptr, nullptr},
        {"actionVisualizeWhitespace", "Visualize whitespace", nullptr, nullptr, nullptr},
        {"actionIncreaseZoom", "Increase", "Ctrl++", nullptr, nullptr},
        {"actionDecreaseZoom", "Decrease", "Ctrl+-", nullptr, nullptr},
        {"actionResetZoomToDefault", "Reset to default", "Ctrl+0", nullptr, nullptr},
        {"actionShowMoreGuesses", "Show more", "Alt++", nullptr, nullptr},
        {"actionShowFewerGuesses", "Show fewer", "Alt+-", nullptr, nullptr},
        {"actionResetGuessesToDefault", "Reset to default", "Alt+0", nullptr, nullptr},
        {"actionStatistics", "&Statistics", nullptr, nullptr, nullptr},
        {"actionManual", "&Manual", "F1", nullptr, nullptr},
        {"actionAbout", "About Nt Linguist", nullptr, nullptr, nullptr},
        {"actionAboutQt", "About Nt", nullptr, nullptr, nullptr},
        {"actionWhatsThis", "&What's This?", "Shift+F1", "help-about", nullptr},
    };
    for (const Def &d : defs) {
        auto *a = new QAction(QString::fromUtf8(d.text), this);
        a->setObjectName(QString::fromLatin1(d.name));
        if (d.keys) {
            QList<QKeySequence> keys;
            for (const QString &k : QString::fromLatin1(d.keys).split(QLatin1Char('|')))
                keys.append(QKeySequence(k));
            a->setShortcuts(keys);
        }
        if (const QIcon drawn = drawnIcon(a->objectName()); !drawn.isNull())
            a->setIcon(drawn);
        else if (d.icon)
            a->setIcon(themeIcon(d.icon));
        if (d.tip)
            a->setToolTip(QString::fromUtf8(d.tip));
    }
    // What's This? texts and the tool tips that are not the action's text, as Qt Linguist has them.
    static const std::pair<const char *, const char *> whatsThis[] = {
        {"actionOpen", "Open a Qt translation source file (TS file) for editing"},
        {"actionSave", "Save changes made to this Qt translation source file"},
        {"actionSaveAs", "Save changes made to this Qt translation source file into a new file."},
        {"actionRelease", "Create a Qt message file suitable for released applications from the current message file."},
        {"actionReleaseAs", "Create a Qt message file suitable for released applications from the current message "
                            "file. The filename will automatically be determined from the name of the TS file."},
        {"actionPrint", "Print a list of all the translation units in the current translation source file."},
        {"actionExit", "Close this window and exit."},
        {"actionUndo", "Undo the last editing operation performed on the current translation."},
        {"actionRedo", "Redo an undone editing operation performed on the translation."},
        {"actionCut", "Copy the selected translation text to the clipboard and deletes it."},
        {"actionCopy", "Copy the selected translation text to the clipboard."},
        {"actionPaste", "Paste the clipboard text into the translation."},
        {"actionSelectAll", "Select the whole translation text."},
        {"actionFind", "Search for some text in the translation source file."},
        {"actionFindNext", "Continue the search where it was left."},
        {"actionSearchAndTranslate", "Replace the translation on all entries that matches the search source text."},
        {"actionBatchTranslation", "Batch translate all entries using the information in the phrase books."},
        {"actionPrevUnfinished", "Move to the previous unfinished item."},
        {"actionNextUnfinished", "Move to the next unfinished item."},
        {"actionPrev", "Move to the previous item."},
        {"actionNext", "Move to the next item."},
        {"actionDone", "Mark this item as done."},
        {"actionDoneAndNext", "Mark this item as done and move to the next unfinished item."},
        {"actionBeginFromSource", "Copies the source text into the translation field."},
        {"actionAccelerators",
         "Toggles the validity check of accelerators, i.e. whether the number of ampersands in the source and "
         "translation text is the same. If the check fails, a message is shown in the warnings window."},
        {"actionSurroundingWhitespace", "Toggles the validity check of surrounding whitespace. If the check fails, a "
                                        "message is shown in the warnings window."},
        {"actionEndingPunctuation", "Toggles the validity check of ending punctuation. If the check fails, a message "
                                    "is shown in the warnings window."},
        {"actionPhraseMatches", "Toggles checking that phrase suggestions are used. If the check fails, a message is "
                                "shown in the warnings window."},
        {"actionPlaceMarkerMatches",
         "Toggles the validity check of place markers, i.e. whether %1, %2, ... are used consistently in the source "
         "text and translation text. If the check fails, a message is shown in the warnings window."},
        {"actionNewPhraseBook", "Create a new phrase book."},
        {"actionOpenPhraseBook", "Open a phrase book to assist translation."},
        {"actionResetSorting", "Sort the items back in the same order as in the message file."},
        {"actionDisplayGuesses", "Set whether or not to display translation guesses."},
        {"actionStatistics", "Display translation statistics."},
        {"actionAboutQt", "Display information about the Nt toolkit."},
        {"actionWhatsThis", "Enter What's This? mode."},
    };
    for (const auto &[name, text] : whatsThis)
        action(QString::fromLatin1(name))->setWhatsThis(QString::fromUtf8(text));
    static const std::pair<const char *, const char *> toolTips[] = {
        {"actionBeginFromSource", "Copies the source text into the translation field"},
        {"actionQmlPreview", "Displays a preview of QML documents."},
        {"actionVisualizeWhitespace", "Toggles visualize whitespace in editors"},
        {"actionManual", "Displays the manual for Nt Linguist."},
        {"actionAbout", "Displays information about Nt Linguist."},
    };
    for (const auto &[name, text] : toolTips)
        action(QString::fromLatin1(name))->setToolTip(QString::fromUtf8(text));
    for (const char *name :
         {"actionAccelerators", "actionSurroundingWhitespace", "actionEndingPunctuation", "actionPhraseMatches",
          "actionPlaceMarkerMatches", "actionDisplayGuesses", "actionQmlPreview", "actionVisualizeWhitespace"}) {
        action(QString::fromLatin1(name))->setCheckable(true);
        action(QString::fromLatin1(name))->setChecked(true);
    }
    action(QStringLiteral("actionLengthVariants"))->setCheckable(true);
    // Nt has no Qt Quick to draw a QML document with: a .qml file shows in the source view, as Qt Linguist shows it
    // with QML preview off.
    action(QStringLiteral("actionQmlPreview"))->setChecked(false);
    action(QStringLiteral("actionQmlPreview"))->setEnabled(false);

    connect(action(QStringLiteral("actionOpen")), &QAction::triggered, this, [this] { open(false); });
    connect(action(QStringLiteral("actionOpenAux")), &QAction::triggered, this, [this] { open(true); });
    connect(action(QStringLiteral("actionSaveAll")), &QAction::triggered, this, [this] { saveAll(); });
    connect(action(QStringLiteral("actionVisualizeWhitespace")), &QAction::toggled, m_editor,
            &MessageEditor::setVisualizeWhitespace);
    connect(action(QStringLiteral("actionLengthVariants")), &QAction::toggled, m_editor,
            &MessageEditor::setLengthVariants);
    connect(action(QStringLiteral("actionIncreaseZoom")), &QAction::triggered, m_editor, &MessageEditor::zoomIn);
    connect(action(QStringLiteral("actionDecreaseZoom")), &QAction::triggered, m_editor, &MessageEditor::zoomOut);
    connect(action(QStringLiteral("actionResetZoomToDefault")), &QAction::triggered, m_editor,
            &MessageEditor::resetZoom);
    connect(action(QStringLiteral("actionSave")), &QAction::triggered, this, [this] { save(); });
    connect(action(QStringLiteral("actionSaveAs")), &QAction::triggered, this, &MainWindow::saveAs);
    connect(action(QStringLiteral("actionReleaseAll")), &QAction::triggered, this, &MainWindow::releaseAll);
    connect(action(QStringLiteral("actionRelease")), &QAction::triggered, this, [this] { release(currentModel()); });
    connect(action(QStringLiteral("actionReleaseAs")), &QAction::triggered, this, &MainWindow::releaseAs);
    connect(action(QStringLiteral("actionCloseAll")), &QAction::triggered, this, &MainWindow::closeAll);
    connect(action(QStringLiteral("actionClose")), &QAction::triggered, this, &MainWindow::closeCurrent);
    connect(action(QStringLiteral("actionExit")), &QAction::triggered, this, &QWidget::close);
    const auto onEditor = [this](void (QTextEdit::*f)()) {
        return [this, f] {
            if (auto *e = qobject_cast<QTextEdit *>(QApplication::focusWidget()))
                (e->*f)();
        };
    };
    connect(action(QStringLiteral("actionUndo")), &QAction::triggered, this, onEditor(&QTextEdit::undo));
    connect(action(QStringLiteral("actionRedo")), &QAction::triggered, this, onEditor(&QTextEdit::redo));
    connect(action(QStringLiteral("actionCut")), &QAction::triggered, this, onEditor(&QTextEdit::cut));
    connect(action(QStringLiteral("actionCopy")), &QAction::triggered, this, onEditor(&QTextEdit::copy));
    connect(action(QStringLiteral("actionPaste")), &QAction::triggered, this, onEditor(&QTextEdit::paste));
    connect(action(QStringLiteral("actionSelectAll")), &QAction::triggered, this, onEditor(&QTextEdit::selectAll));
    connect(action(QStringLiteral("actionPrevUnfinished")), &QAction::triggered, this, [this] { move(false, true); });
    connect(action(QStringLiteral("actionNextUnfinished")), &QAction::triggered, this, [this] { move(true, true); });
    connect(action(QStringLiteral("actionPrev")), &QAction::triggered, this, [this] { move(false, false); });
    connect(action(QStringLiteral("actionNext")), &QAction::triggered, this, [this] { move(true, false); });
    connect(action(QStringLiteral("actionDone")), &QAction::triggered, this, [this] { done(false); });
    connect(action(QStringLiteral("actionDoneAndNext")), &QAction::triggered, this, [this] { done(true); });
    connect(action(QStringLiteral("actionBeginFromSource")), &QAction::triggered, this, &MainWindow::copyFromSource);
    for (const char *name : {"actionAccelerators", "actionSurroundingWhitespace", "actionEndingPunctuation",
                             "actionPhraseMatches", "actionPlaceMarkerMatches"})
        connect(action(QString::fromLatin1(name)), &QAction::toggled, this, &MainWindow::updateChecks);
    connect(action(QStringLiteral("actionFind")), &QAction::triggered, this, [this] { findDialog()->find(); });
    connect(action(QStringLiteral("actionFindNext")), &QAction::triggered, this, [this] { find(true); });
    connect(action(QStringLiteral("actionFindPrev")), &QAction::triggered, this, [this] { find(false); });
    connect(action(QStringLiteral("actionSearchAndTranslate")), &QAction::triggered, this, [this] {
        TranslateDialog *d = translateDialog();
        const int model = currentModel();
        d->setWindowTitle(
            QStringLiteral("Search And Translate in '%1' - %2")
                .arg(model >= 0 ? QFileInfo(m_data->model(model)->fileName()).completeBaseName() : QString(),
                     QString::fromLatin1(kTitle)));
        m_translateAt = {-1, -1};
        d->show();
        d->raise();
        d->activateWindow();
        d->findWhat()->setFocus();
    });
    connect(action(QStringLiteral("actionBatchTranslation")), &QAction::triggered, this, [this] {
        BatchTranslationDialog *d = batchTranslationDialog();
        const int model = currentModel();
        d->setWindowTitle(
            QStringLiteral("Batch Translation of '%1' - %2")
                .arg(model >= 0 ? QFileInfo(m_data->model(model)->fileName()).completeBaseName() : QString(),
                     QString::fromLatin1(kTitle)));
        d->setPhraseBooks(m_phraseBooks);
        d->show();
        d->raise();
        d->activateWindow();
    });
    connect(action(QStringLiteral("actionStatistics")), &QAction::triggered, this, [this] {
        StatisticsDialog *d = statisticsDialog();
        d->setStatistics(m_data->statistics());
        d->show();
        d->raise();
        d->activateWindow();
    });
    connect(action(QStringLiteral("actionTranslationFileSettings")), &QAction::triggered, this,
            &MainWindow::translationFileSettings);
    connect(action(QStringLiteral("actionNewPhraseBook")), &QAction::triggered, this, &MainWindow::newPhraseBook);
    connect(action(QStringLiteral("actionOpenPhraseBook")), &QAction::triggered, this,
            &MainWindow::openPhraseBookDialog);
    connect(action(QStringLiteral("actionAddToPhraseBook")), &QAction::triggered, this,
            qOverload<>(&MainWindow::addToPhraseBook));
    connect(action(QStringLiteral("actionDisplayGuesses")), &QAction::toggled, this, &MainWindow::updateGuesses);
    const auto setLimit = [this](int limit) {
        m_guessLimit = std::max(limit, kDefaultGuesses);
        updateGuesses();
    };
    connect(action(QStringLiteral("actionShowMoreGuesses")), &QAction::triggered, this,
            [this, setLimit] { setLimit(m_guessLimit + kGuessStep); });
    connect(action(QStringLiteral("actionShowFewerGuesses")), &QAction::triggered, this,
            [this, setLimit] { setLimit(m_guessLimit - kGuessStep); });
    connect(action(QStringLiteral("actionResetGuessesToDefault")), &QAction::triggered, this,
            [setLimit] { setLimit(kDefaultGuesses); });
    // Ctrl+1 to Ctrl+9 take the guesses.
    for (int i = 0; i < 9; ++i) {
        auto *a = new QAction(this);
        a->setObjectName(QStringLiteral("actionGuess%1").arg(i + 1));
        a->setShortcut(QKeySequence(QStringLiteral("Ctrl+%1").arg(i + 1)));
        connect(a, &QAction::triggered, this, [this, i] { useGuess(i); });
        addAction(a);
    }
    connect(action(QStringLiteral("actionResetSorting")), &QAction::triggered, this, [this] {
        m_contextProxy->sort(-1);
        m_messageProxy->sort(-1);
        m_contextView->header()->setSortIndicatorShown(false);
        m_messageView->header()->setSortIndicatorShown(false);
    });
    connect(action(QStringLiteral("actionWhatsThis")), &QAction::triggered, this,
            [] { QWhatsThis::enterWhatsThisMode(); });
    // The manual is the Nt Linguist page of Nt's documentation, in the browser.
    connect(action(QStringLiteral("actionManual")), &QAction::triggered, this,
            [] { QDesktopServices::openUrl(QUrl(QString::fromLatin1(kManualUrl))); });
    connect(action(QStringLiteral("actionAbout")), &QAction::triggered, this, [this] {
        QString version = QApplication::applicationVersion();
        if (version.isEmpty())
            version = QString::fromLatin1(qVersion());
        QMessageBox box(this);
        box.setWindowTitle(QStringLiteral("About Nt Linguist"));
        box.setIconPixmap(ntLogo(96, devicePixelRatioF()));
        box.setText(QStringLiteral("<h3>Nt Linguist</h3><p>Version %1</p><p>Nt Linguist is a tool for adding "
                                   "translations to Qt and Nt applications.</p><p>Part of Nt, MIT License.</p>")
                        .arg(version.toHtmlEscaped()));
        box.exec();
    });
    connect(action(QStringLiteral("actionAboutQt")), &QAction::triggered, this, [] { QApplication::aboutQt(); });
}

QAction *MainWindow::action(const QString &name) const { return findChild<QAction *>(name); }

void MainWindow::createMenus() {
    const auto add = [this](QMenu *menu, std::initializer_list<const char *> names) {
        for (const char *n : names) {
            if (!n)
                menu->addSeparator();
            else
                menu->addAction(action(QString::fromLatin1(n)));
        }
    };
    QMenu *file = menuBar()->addMenu(QStringLiteral("&File"));
    add(file, {"actionOpen", "actionOpenAux"});
    m_recentMenu = file->addMenu(QStringLiteral("Recently Opened &Files"));
    add(file,
        {nullptr, "actionSaveAll", "actionSave", "actionSaveAs", "actionReleaseAll", "actionRelease", "actionReleaseAs",
         nullptr, "actionPrint", nullptr, "actionCloseAll", "actionClose", nullptr, "actionExit"});
    QMenu *edit = menuBar()->addMenu(QStringLiteral("&Edit"));
    add(edit, {"actionUndo", "actionRedo", nullptr, "actionCut", "actionCopy", "actionPaste", "actionSelectAll",
               nullptr, "actionFind", "actionFindPrev", "actionFindNext", "actionSearchAndTranslate",
               "actionBatchTranslation", "actionTranslationFileSettings"});
    QMenu *translation = menuBar()->addMenu(QStringLiteral("&Translation"));
    add(translation, {"actionPrevUnfinished", "actionNextUnfinished", "actionPrev", "actionNext", "actionDone",
                      "actionDoneAndNext", "actionBeginFromSource"});
    QMenu *validation = menuBar()->addMenu(QStringLiteral("V&alidation"));
    add(validation, {"actionAccelerators", "actionSurroundingWhitespace", "actionEndingPunctuation",
                     "actionPhraseMatches", "actionPlaceMarkerMatches"});
    QMenu *phrases = menuBar()->addMenu(QStringLiteral("&Phrases"));
    add(phrases, {"actionNewPhraseBook", "actionOpenPhraseBook"});
    // One entry for each open book, filled by phraseBooksChanged().
    m_closeBookMenu = phrases->addMenu(QStringLiteral("&Close Phrase Book"));
    phrases->addSeparator();
    m_editBookMenu = phrases->addMenu(QStringLiteral("&Edit Phrase Book"));
    m_printBookMenu = phrases->addMenu(QStringLiteral("&Print Phrase Book"));
    add(phrases, {"actionAddToPhraseBook"});
    QMenu *view = menuBar()->addMenu(QStringLiteral("&View"));
    add(view, {"actionResetSorting", "actionDisplayGuesses", "actionQmlPreview", "actionLengthVariants",
               "actionVisualizeWhitespace", nullptr});
    QMenu *zoom = view->addMenu(QStringLiteral("&Zoom"));
    add(zoom, {"actionIncreaseZoom", "actionDecreaseZoom", nullptr, "actionResetZoomToDefault"});
    QMenu *guesses = view->addMenu(QStringLiteral("Guesses"));
    add(guesses, {"actionShowMoreGuesses", "actionShowFewerGuesses", nullptr, "actionResetGuessesToDefault"});
    view->addSeparator();
    QMenu *toolbars = view->addMenu(QStringLiteral("&Toolbars"));
    QMenu *views = view->addMenu(QStringLiteral("Vie&ws"));
    add(view, {"actionStatistics"});
    // Filled once the tool bars and docks exist.
    connect(toolbars, &QMenu::aboutToShow, this, [this, toolbars] {
        toolbars->clear();
        for (QToolBar *t : std::as_const(m_toolBars))
            toolbars->addAction(t->toggleViewAction());
    });
    connect(views, &QMenu::aboutToShow, this, [this, views] {
        views->clear();
        for (QDockWidget *d : std::as_const(m_docks))
            views->addAction(d->toggleViewAction());
    });
    QMenu *help = menuBar()->addMenu(QStringLiteral("&Help"));
    add(help, {"actionManual", "actionAbout", "actionAboutQt", "actionWhatsThis"});
}

void MainWindow::createToolBars() {
    const auto add = [this](const char *title, const char *name, std::initializer_list<const char *> actions,
                            bool visible) {
        QToolBar *t = addToolBar(QString::fromLatin1(title));
        t->setObjectName(QString::fromLatin1(name));
        for (const char *a : actions) {
            if (!a)
                t->addSeparator();
            else
                t->addAction(action(QString::fromLatin1(a)));
        }
        t->setVisible(visible);
        m_toolBars.append(t);
    };
    add("File", "FileToolbar", {"actionOpen", "actionSaveAll", "actionPrint", nullptr, "actionOpenPhraseBook"}, true);
    add("Edit", "EditToolbar",
        {"actionUndo", "actionRedo", nullptr, "actionCut", "actionCopy", "actionPaste", nullptr, "actionFind"}, false);
    add("Translation", "TranslationToolbar",
        {"actionPrev", "actionNext", "actionPrevUnfinished", "actionNextUnfinished", "actionDone", "actionDoneAndNext"},
        true);
    add("Validation", "ValidationToolbar",
        {"actionAccelerators", "actionSurroundingWhitespace", "actionEndingPunctuation", "actionPhraseMatches",
         "actionPlaceMarkerMatches"},
        true);
    add("Help", "HelpToolbar", {"actionWhatsThis"}, false);
}

void MainWindow::createDocks() {
    const auto dock = [this](const char *title, const char *name, QWidget *content) {
        auto *d = new QDockWidget(QString::fromLatin1(title), this);
        d->setObjectName(QString::fromLatin1(name));
        d->setFeatures(QDockWidget::DockWidgetClosable | QDockWidget::DockWidgetMovable |
                       QDockWidget::DockWidgetFloatable);
        d->setWidget(content);
        m_docks.append(d);
        return d;
    };
    m_contextView = makeView(this);
    m_contextView->setWhatsThis(QStringLiteral("This panel lists the source contexts."));
    m_contextView->setModel(m_contextProxy);
    m_contextView->setItemDelegate(new TintDelegate(m_data, m_contextView));
    m_messageView = makeView(this);
    m_messageView->setModel(m_messageProxy);
    m_messageView->setItemDelegate(new TintDelegate(m_data, m_messageView));
    // Sources and Forms: the source view, and the form previews to come, one at a time.
    m_sources = new QStackedWidget(this);
    m_sourceView = new SourceCodeView(m_sources);
    m_sources->addWidget(m_sourceView);
    m_formView = new FormPreviewView(m_sources);
    m_sources->addWidget(m_formView);
    QWidget *sources = m_sources;
    m_phrases = new QTreeView(this);
    m_phrases->setObjectName(QStringLiteral("phrase list view"));
    m_phrases->setRootIsDecorated(false);
    m_phrases->setUniformRowHeights(true);
    m_phrases->setAlternatingRowColors(true);
    m_phrases->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_phraseModel = new QStandardItemModel(0, 3, this);
    m_phraseModel->setHorizontalHeaderLabels(
        {QStringLiteral("Source phrase"), QStringLiteral("Translation"), QStringLiteral("Definition")});
    m_phrases->setModel(m_phraseModel);
    connect(m_phrases, &QAbstractItemView::doubleClicked, this,
            [this](const QModelIndex &i) { usePhraseRow(i.row()); });
    QWidget *phrases = m_phrases;
    m_warnings = new QListWidget(this);
    m_warnings->setObjectName(QStringLiteral("ErrorsView"));
    m_warnings->setEditTriggers(QAbstractItemView::NoEditTriggers);
    QWidget *warnings = m_warnings;

    QDockWidget *context = dock("Context", "ContextDockWidget", m_contextView);
    QDockWidget *strings = dock("Strings", "StringsDockWidget", m_messageView);
    QDockWidget *phrase = dock("Phrases and guesses", "PhrasesDockwidget", phrases);
    QDockWidget *source = dock("Sources and Forms", "SourceAndFormDock", sources);
    QDockWidget *errors = dock("Warnings", "ErrorsDockWidget", warnings);
    // The Context dock runs down the whole left side, beside the docks above and under the editor.
    setCorner(Qt::TopLeftCorner, Qt::LeftDockWidgetArea);
    setCorner(Qt::BottomLeftCorner, Qt::LeftDockWidgetArea);
    addDockWidget(Qt::LeftDockWidgetArea, context);
    addDockWidget(Qt::TopDockWidgetArea, strings);
    splitDockWidget(strings, source, Qt::Horizontal);
    addDockWidget(Qt::BottomDockWidgetArea, phrase);
    splitDockWidget(phrase, errors, Qt::Horizontal);
    // The order of the Views menu.
    m_docks = {context, strings, phrase, source, errors};

    connect(m_contextView->selectionModel(), &QItemSelectionModel::currentChanged, this, &MainWindow::contextChanged);
    connect(m_messageView->selectionModel(), &QItemSelectionModel::currentChanged, this, &MainWindow::messageChanged);
}

int MainWindow::currentContext() const {
    const QModelIndex i = m_contextView->currentIndex();
    return i.isValid() ? m_contextProxy->mapToSource(i).row() : -1;
}

int MainWindow::currentMessage() const {
    const QModelIndex i = m_messageView->currentIndex();
    return i.isValid() ? m_messageProxy->mapToSource(i).row() : -1;
}

int MainWindow::currentModel() const {
    const int m = m_editor->currentModel();
    return m >= 0 && m < m_data->modelCount() ? m : (m_data->modelCount() ? 0 : -1);
}

void MainWindow::contextChanged() {
    const int context = currentContext();
    if (context == m_messageModel->context())
        return;
    m_messageModel->setContext(context);
    if (m_messageProxy->rowCount())
        m_messageView->setCurrentIndex(m_messageProxy->index(0, m_data->modelCount()));
    else
        m_editor->showMessage(-1, -1);
    updateWarnings();
    updateGuesses();
}

void MainWindow::messageChanged() {
    m_editor->showMessage(m_messageModel->context(), currentMessage());
    updateSource();
    updateWarnings();
    updateGuesses();
    updateActions();
}

void MainWindow::updateSource() {
    const int context = m_messageModel->context();
    const int message = currentMessage();
    // The current file's message, else the first file's that has it; its first location, from that file's folder.
    const Message *m = nullptr;
    int owner = currentModel();
    if (context >= 0 && message >= 0 && owner >= 0) {
        m = m_data->message(context, message, owner);
        for (int i = 0; !m && i < m_data->modelCount(); ++i) {
            m = m_data->message(context, message, i);
            owner = i;
        }
    }
    if (!m || m->locations.isEmpty() || m->locations.first().fileName.isEmpty()) {
        m_sources->setCurrentWidget(m_sourceView);
        m_sourceView->setSourceContext(QString(), 0);
        return;
    }
    const QDir dir = QFileInfo(m_data->model(owner)->fileName()).absoluteDir();
    const NtLinguist::Location &location = m->locations.first();
    const QString file = QDir::cleanPath(dir.absoluteFilePath(location.fileName));
    if (file.endsWith(QLatin1String(".ui"), Qt::CaseInsensitive)) {
        // A form: its texts as the file `owner` translates them.
        const auto translate = [this, owner](const FormPreviewView::Key &key) {
            for (int c = 0; c < int(m_data->contexts().size()); ++c) {
                const MultiDataModel::MultiContext &ctx = m_data->contexts().at(c);
                if (ctx.name != key.context)
                    continue;
                for (int i = 0; i < int(ctx.messages.size()); ++i) {
                    const MultiDataModel::MultiMessage &mm = ctx.messages.at(i);
                    if (mm.sourceText != key.source || mm.comment != key.comment)
                        continue;
                    const Message *t = m_data->message(c, i, owner);
                    return t ? t->translations.value(0).section(NtLinguist::kVariantSeparator, 0, 0) : QString();
                }
            }
            return QString();
        };
        const bool reload = m_formStale || owner != m_formModel;
        m_formStale = false;
        m_formModel = owner;
        if (m_formView->setSourceContext(file, translate, {m->context, m->sourceText, m->comment}, reload)) {
            m_sources->setCurrentWidget(m_formView);
            return;
        }
    }
    m_sources->setCurrentWidget(m_sourceView);
    m_sourceView->setSourceContext(file, location.line);
}

void MainWindow::updateGuesses() {
    m_phraseModel->removeRows(0, m_phraseModel->rowCount());
    m_guesses.clear();
    m_phraseRows.clear();
    const int context = m_messageModel->context();
    const int message = currentMessage();
    const int model = currentModel();
    if (context < 0 || message < 0 || model < 0)
        return;
    // The phrases of the books first, then the guesses.
    if (const Message *m = m_data->anyMessage(context, message))
        m_phraseRows = m_data->phrases().matches(m->sourceText);
    for (const Phrase &p : std::as_const(m_phraseRows)) {
        QList<QStandardItem *> row;
        for (const QString &text : {p.source, p.target, p.definition}) {
            auto *item = new QStandardItem(text);
            item->setToolTip(text);
            row.append(item);
        }
        m_phraseModel->appendRow(row);
    }
    if (!action(QStringLiteral("actionDisplayGuesses"))->isChecked())
        return;
    m_guesses = m_data->guesses(context, message, model, m_guessLimit);
    for (qsizetype i = 0; i < m_guesses.size(); ++i) {
        const MultiDataModel::Guess &g = m_guesses.at(i);
        const QString definition =
            QStringLiteral("Guess from '%1' (Ctrl+%2)").arg(m_data->contexts().at(g.context).name).arg(i + 1);
        QList<QStandardItem *> row;
        for (const QString &text : {g.source, g.translation, definition}) {
            auto *item = new QStandardItem(text);
            item->setToolTip(text);
            row.append(item);
        }
        m_phraseModel->appendRow(row);
    }
}

void MainWindow::useGuess(int index) {
    const int model = currentModel();
    if (index < 0 || index >= m_guesses.size() || model < 0 || m_data->model(model)->isReadOnly())
        return;
    if (m_editor->currentForm() < 0)
        m_editor->focusTranslation(model);
    m_editor->setCurrentTranslation(m_guesses.at(index).translation);
}

void MainWindow::usePhraseRow(int row) {
    if (row < m_phraseRows.size()) {
        const int model = currentModel();
        if (row < 0 || model < 0 || m_data->model(model)->isReadOnly())
            return;
        if (m_editor->currentForm() < 0)
            m_editor->focusTranslation(model);
        m_editor->setCurrentTranslation(m_phraseRows.at(row).target);
        return;
    }
    useGuess(row - int(m_phraseRows.size()));
}

void MainWindow::updateChecks() {
    Checks checks;
    checks.accelerators = action(QStringLiteral("actionAccelerators"))->isChecked();
    checks.surroundingWhitespace = action(QStringLiteral("actionSurroundingWhitespace"))->isChecked();
    checks.endingPunctuation = action(QStringLiteral("actionEndingPunctuation"))->isChecked();
    checks.placeMarkers = action(QStringLiteral("actionPlaceMarkerMatches"))->isChecked();
    checks.phraseMatches = action(QStringLiteral("actionPhraseMatches"))->isChecked();
    m_data->setChecks(checks);
}

void MainWindow::updateWarnings() {
    m_warnings->clear();
    const int context = m_messageModel->context();
    const int message = currentMessage();
    QStringList all;
    if (context >= 0 && message >= 0) {
        const int n = m_data->modelCount();
        for (int model = 0; model < n; ++model) {
            const QString prefix = n > 1 ? m_data->model(model)->languageName() + QStringLiteral(": ") : QString();
            for (const QString &w : m_data->warnings(context, message, model))
                all.append(prefix + w);
        }
    }
    const QIcon icon = stateIcon(State::Unfinished, true);
    for (const QString &w : all)
        m_warnings->addItem(new QListWidgetItem(icon, w));
    if (all.isEmpty())
        statusBar()->clearMessage();
    else
        statusBar()->showMessage(all.first());
}

void MainWindow::setCurrentMessage(int context, int message) {
    const QModelIndex c = m_contextProxy->mapFromSource(m_contextModel->index(context, m_data->modelCount()));
    m_contextView->setCurrentIndex(c);
    m_contextView->scrollTo(c);
    m_messageModel->setContext(context);
    const QModelIndex m = m_messageProxy->mapFromSource(m_messageModel->index(message, m_data->modelCount()));
    m_messageView->setCurrentIndex(m);
    m_messageView->scrollTo(m);
    m_editor->showMessage(context, message);
}

bool MainWindow::openFiles(const QStringList &files, bool readOnly) {
    bool ok = true;
    QStringList opened;
    for (const QString &f : files) {
        QString error;
        if (m_data->open(f, readOnly, &error)) {
            opened.append(QFileInfo(f).absoluteFilePath());
        } else {
            QMessageBox::warning(this, QString::fromLatin1(kTitle), error);
            ok = false;
        }
    }
    // The files opened together come back together from File > Recently Opened Files.
    if (!opened.isEmpty())
        addRecentFiles(opened);
    return ok;
}

void MainWindow::open(bool readOnly) {
    const QStringList files = QFileDialog::getOpenFileNames(
        this, readOnly ? QStringLiteral("Open Translation Files") : QStringLiteral("Open Translation Files"),
        QSettings().value(settingsKey("RecentlyOpenedDirectory"), QDir::currentPath()).toString(),
        QStringLiteral("Qt translation sources (*.ts);;All files (*)"));
    if (files.isEmpty())
        return;
    QSettings().setValue(settingsKey("RecentlyOpenedDirectory"), QFileInfo(files.first()).absolutePath());
    openFiles(files, readOnly);
}

bool MainWindow::save(int model) {
    if (model < 0)
        model = currentModel();
    if (model < 0 || m_data->model(model)->isReadOnly())
        return true;
    QString error;
    if (!m_data->model(model)->save(QString(), &error)) {
        QMessageBox::warning(this, QString::fromLatin1(kTitle), error);
        return false;
    }
    statusBar()->showMessage(QStringLiteral("File saved."), 2000);
    emit m_data->modifiedChanged();
    return true;
}

bool MainWindow::saveAll() {
    bool ok = true;
    for (int i = 0; i < m_data->modelCount(); ++i)
        if (m_data->isModified(i))
            ok = save(i) && ok;
    return ok;
}

void MainWindow::saveAs() {
    const int model = currentModel();
    if (model < 0)
        return;
    const QString name = QFileDialog::getSaveFileName(this, QString(), m_data->model(model)->fileName(),
                                                      QStringLiteral("Qt translation sources (*.ts);;All files (*)"));
    if (name.isEmpty())
        return;
    QString error;
    if (!m_data->model(model)->save(name, &error))
        QMessageBox::warning(this, QString::fromLatin1(kTitle), error);
    else
        addRecentFiles({QFileInfo(name).absoluteFilePath()});
    emit m_data->modifiedChanged();
}

void MainWindow::release(int model, const QString &fileName) {
    if (model < 0)
        return;
    const DataModel *m = m_data->model(model);
    QString target = fileName;
    if (target.isEmpty()) {
        const QFileInfo info(m->fileName());
        target = info.absolutePath() + QLatin1Char('/') + info.completeBaseName() + QStringLiteral(".qm");
    }
    QString error;
    if (!m->release(target, &error))
        QMessageBox::warning(this, QString::fromLatin1(kTitle), error);
    else
        statusBar()->showMessage(QStringLiteral("File created."), 2000);
}

void MainWindow::releaseAll() {
    for (int i = 0; i < m_data->modelCount(); ++i)
        release(i);
}

void MainWindow::releaseAs() {
    const int model = currentModel();
    if (model < 0)
        return;
    const QFileInfo info(m_data->model(model)->fileName());
    const QString name = QFileDialog::getSaveFileName(
        this, QStringLiteral("Release"),
        info.absolutePath() + QLatin1Char('/') + info.completeBaseName() + QStringLiteral(".qm"),
        QStringLiteral("Qt message files for released applications (*.qm)\nAll files (*)"));
    if (!name.isEmpty())
        release(model, name);
}

bool MainWindow::maybeSave() {
    if (!m_data->isModified())
        return true;
    const auto answer = QMessageBox::information(this, QString::fromLatin1(kTitle),
                                                 QStringLiteral("Do you want to save the modified files?"),
                                                 QMessageBox::Yes | QMessageBox::No | QMessageBox::Cancel);
    if (answer == QMessageBox::Cancel)
        return false;
    return answer == QMessageBox::No || saveAll();
}

void MainWindow::closeCurrent() {
    const int model = currentModel();
    if (model < 0)
        return;
    if (m_data->isModified(model)) {
        const auto answer = QMessageBox::information(
            this, QString::fromLatin1(kTitle),
            QStringLiteral("Do you want to save '%1'?").arg(QDir::toNativeSeparators(m_data->model(model)->fileName())),
            QMessageBox::Yes | QMessageBox::No | QMessageBox::Cancel);
        if (answer == QMessageBox::Cancel || (answer == QMessageBox::Yes && !save(model)))
            return;
    }
    m_data->close(model);
}

void MainWindow::closeAll() {
    if (maybeSave())
        m_data->closeAll();
}

void MainWindow::closeEvent(QCloseEvent *event) {
    if (!maybeSave() || !maybeSavePhraseBooks()) {
        event->ignore();
        return;
    }
    writeSettings();
    event->accept();
}

QString MainWindow::settingsKey(const char *key) {
    // Linguist keeps its settings in a group named after the version, here Nt's major and minor version.
    return QStringLiteral("%1.%2/%3").arg(QT_VERSION_MAJOR).arg(QT_VERSION_MINOR).arg(QString::fromLatin1(key));
}

void MainWindow::readSettings() {
    QSettings settings;
    const auto value = [&settings](const char *key, const QVariant &fallback = {}) {
        return settings.value(settingsKey(key), fallback);
    };
    if (!restoreGeometry(value("Geometry/WindowGeometry").toByteArray()))
        resize(1100, 800);
    restoreState(value("MainWindowState").toByteArray());
    m_phrases->header()->restoreState(value("PhraseViewHeader").toByteArray());
    const auto check = [this, &value](const char *name, const char *key) {
        action(QString::fromLatin1(name))->setChecked(value(key, true).toBool());
    };
    check("actionAccelerators", "Validators/Accelerator");
    check("actionEndingPunctuation", "Validators/EndingPunctuation");
    check("actionPhraseMatches", "Validators/PhraseMatch");
    check("actionPlaceMarkerMatches", "Validators/PlaceMarkers");
    check("actionSurroundingWhitespace", "Validators/SurroundingWhitespace");
    check("actionVisualizeWhitespace", "Options/VisualizeWhitespace");
    action(QStringLiteral("actionLengthVariants"))->setChecked(value("Options/LengthVariants", false).toBool());
    m_guessLimit = std::max(kDefaultGuesses, value("Options/NumberOfGuesses", kDefaultGuesses).toInt());
    m_editor->setFontSize(value("Options/EditorFontsize", m_editor->fontSize()).toDouble());
    const int books = settings.beginReadArray(settingsKey("OpenedPhraseBooks"));
    QStringList bookFiles;
    for (int i = 0; i < books; ++i) {
        settings.setArrayIndex(i);
        bookFiles.append(settings.value(QStringLiteral("FileName")).toString());
    }
    settings.endArray();
    for (const QString &f : std::as_const(bookFiles))
        if (QFileInfo::exists(f))
            openPhraseBook(f);
}

void MainWindow::writeSettings() {
    QSettings settings;
    const auto set = [&settings](const char *key, const QVariant &value) {
        settings.setValue(settingsKey(key), value);
    };
    set("Geometry/WindowGeometry", saveGeometry());
    set("MainWindowState", saveState());
    set("PhraseViewHeader", m_phrases->header()->saveState());
    const auto checked = [this](const char *name) { return action(QString::fromLatin1(name))->isChecked(); };
    set("Validators/Accelerator", checked("actionAccelerators"));
    set("Validators/EndingPunctuation", checked("actionEndingPunctuation"));
    set("Validators/PhraseMatch", checked("actionPhraseMatches"));
    set("Validators/PlaceMarkers", checked("actionPlaceMarkerMatches"));
    set("Validators/SurroundingWhitespace", checked("actionSurroundingWhitespace"));
    set("Options/VisualizeWhitespace", checked("actionVisualizeWhitespace"));
    set("Options/LengthVariants", checked("actionLengthVariants"));
    set("Options/NumberOfGuesses", m_guessLimit);
    set("Options/EditorFontsize", m_editor->fontSize());
    settings.beginWriteArray(settingsKey("OpenedPhraseBooks"), static_cast<int>(m_phraseBooks.size()));
    for (qsizetype i = 0; i < m_phraseBooks.size(); ++i) {
        settings.setArrayIndex(static_cast<int>(i));
        settings.setValue(QStringLiteral("FileName"), m_phraseBooks.at(i)->fileName());
    }
    settings.endArray();
}

QList<QStringList> MainWindow::recentFiles() {
    QList<QStringList> groups;
    const QVariantList list = QSettings().value(settingsKey("RecentlyOpenedFiles")).toList();
    for (const QVariant &v : list)
        if (QStringList files = v.toStringList(); !files.isEmpty())
            groups.append(files);
    return groups;
}

void MainWindow::addRecentFiles(const QStringList &files) {
    QList<QStringList> groups = recentFiles();
    groups.removeAll(files);
    groups.prepend(files);
    while (groups.size() > kMaxRecentFiles)
        groups.removeLast();
    QVariantList list;
    for (const QStringList &g : std::as_const(groups))
        list.append(g);
    QSettings().setValue(settingsKey("RecentlyOpenedFiles"), list);
    updateRecentFiles();
}

QString MainWindow::recentFileName(const QString &fileName) {
    // Relative to the current directory when the file is inside it, like Linguist.
    const QString dir = QDir::currentPath() + QLatin1Char('/');
    return QDir::toNativeSeparators(fileName.startsWith(dir) ? fileName.mid(dir.size()) : fileName);
}

QString MainWindow::recentGroupName(const QStringList &files) {
    // "dir/app_{de,fr}.ts": the text the names share before and after the part that differs.
    QStringList names;
    for (const QString &f : files)
        names.append(recentFileName(f));
    qsizetype shortest = names.constFirst().size();
    for (const QString &n : std::as_const(names))
        shortest = std::min(shortest, n.size());
    qsizetype prefix = 0;
    while (prefix < shortest && std::all_of(
                                    names.cbegin(), names.cend(),
                                    [&](const QString &n) { return n.at(prefix) == names.constFirst().at(prefix); }))
        ++prefix;
    qsizetype suffix = 0;
    while (prefix + suffix < shortest && std::all_of(
                                             names.cbegin(), names.cend(),
                                             [&](const QString &n) {
                                                 return n.at(n.size() - 1 - suffix) ==
                                                        names.constFirst().at(names.constFirst().size() - 1 - suffix);
                                             }))
        ++suffix;
    QStringList middles;
    for (const QString &n : std::as_const(names))
        middles.append(n.mid(prefix, n.size() - prefix - suffix));
    const QString &first = names.constFirst();
    return first.left(prefix) + QLatin1Char('{') + middles.join(QLatin1Char(',')) + QLatin1Char('}') +
           first.right(suffix);
}

void MainWindow::updateRecentFiles() {
    m_recentMenu->clear();
    const QList<QStringList> groups = recentFiles();
    for (const QStringList &files : groups) {
        if (files.size() == 1) {
            QAction *a = m_recentMenu->addAction(recentFileName(files.constFirst()));
            connect(a, &QAction::triggered, this, [this, files] { openFiles(files); });
            continue;
        }
        QMenu *group = m_recentMenu->addMenu(recentGroupName(files));
        connect(group->addAction(QStringLiteral("All")), &QAction::triggered, this,
                [this, files] { openFiles(files); });
        for (const QString &f : files)
            connect(group->addAction(recentFileName(f)), &QAction::triggered, this, [this, f] { openFiles({f}); });
    }
    m_recentMenu->setEnabled(!groups.isEmpty());
}

void MainWindow::updateTitle() {
    const QString title = m_data->title();
    setWindowTitle(title.isEmpty() ? QString::fromLatin1(kTitle) + QStringLiteral("[*]")
                                   : title + QStringLiteral("[*] - ") + QString::fromLatin1(kTitle));
    setWindowModified(m_data->isModified());
    m_modified->setVisible(m_data->isModified());
}

void MainWindow::updateCounter() {
    if (!m_data->modelCount()) {
        m_counter->clear();
        m_counter->setToolTip(QString());
        return;
    }
    const int finished = m_data->finishedCount();
    const int all = m_data->messageCount();
    m_counter->setText(QStringLiteral(" %1/%2 ").arg(finished).arg(all));
    m_counter->setToolTip(QStringLiteral("%1 unfinished message(s) left.").arg(all - finished));
}

void MainWindow::updateActions() {
    const bool files = m_data->modelCount() > 0;
    const int model = currentModel();
    const bool writable = model >= 0 && !m_data->model(model)->isReadOnly();
    for (const char *name : {"actionSaveAll", "actionReleaseAll", "actionCloseAll", "actionPrev", "actionNext",
                             "actionPrevUnfinished", "actionNextUnfinished"})
        action(QString::fromLatin1(name))->setEnabled(files);
    action(QStringLiteral("actionSaveAll"))->setEnabled(m_data->isModified());
    action(QStringLiteral("actionSave"))->setEnabled(model >= 0 && writable && m_data->isModified(model));
    for (const char *name : {"actionSaveAs", "actionRelease", "actionReleaseAs", "actionClose"})
        action(QString::fromLatin1(name))->setEnabled(model >= 0);
    action(QStringLiteral("actionTranslationFileSettings"))->setEnabled(writable);
    action(QStringLiteral("actionFind"))->setEnabled(files);
    action(QStringLiteral("actionSearchAndTranslate"))->setEnabled(writable);
    action(QStringLiteral("actionBatchTranslation"))->setEnabled(writable);
    action(QStringLiteral("actionStatistics"))->setEnabled(files);
    action(QStringLiteral("actionPrint"))->setEnabled(files);
    action(QStringLiteral("actionFindNext"))->setEnabled(files && !m_findOptions.text.isEmpty());
    action(QStringLiteral("actionFindPrev"))->setEnabled(files && !m_findOptions.text.isEmpty());
    action(QStringLiteral("actionAddToPhraseBook"))->setEnabled(!m_phraseBooks.isEmpty() && currentMessage() >= 0);
    const bool message = currentMessage() >= 0 && writable;
    for (const char *name : {"actionDone", "actionDoneAndNext", "actionBeginFromSource"})
        action(QString::fromLatin1(name))->setEnabled(message);
    auto *edit = qobject_cast<QTextEdit *>(QApplication::focusWidget());
    auto *format = qobject_cast<FormatTextEdit *>(edit);
    const bool editable = edit && !edit->isReadOnly();
    action(QStringLiteral("actionUndo"))->setEnabled(editable && format && format->canUndo());
    action(QStringLiteral("actionRedo"))->setEnabled(editable && format && format->canRedo());
    const bool selection = edit && edit->textCursor().hasSelection();
    action(QStringLiteral("actionCut"))->setEnabled(editable && selection);
    action(QStringLiteral("actionCopy"))->setEnabled(selection);
    action(QStringLiteral("actionPaste"))->setEnabled(editable);
}

QList<int> MainWindow::messageOrder(int context) const {
    // The order of the Strings view, also for the contexts it does not show.
    const int column = m_messageProxy->sortColumn();
    QList<int> order;
    const int n = int(m_data->contexts().at(context).messages.size());
    for (int i = 0; i < n; ++i)
        order.append(i);
    if (column < 0)
        return order;
    MessageModel model(m_data);
    model.setContext(context);
    SortProxy proxy(m_data->modelCount(), nullptr);
    proxy.setSourceModel(&model);
    proxy.sort(column, m_messageProxy->sortOrder());
    order.clear();
    for (int r = 0; r < proxy.rowCount(); ++r)
        order.append(proxy.mapToSource(proxy.index(r, 0)).row());
    return order;
}

void MainWindow::move(bool forward, bool unfinishedOnly) {
    if (m_data->contexts().isEmpty())
        return;
    const QList<std::pair<int, int>> all = viewOrder(false);
    if (all.isEmpty())
        return;
    const std::pair<int, int> current{m_messageModel->context(), currentMessage()};
    qsizetype at = all.indexOf(current);
    const qsizetype count = all.size();
    if (at < 0)
        at = forward ? -1 : 0;
    for (qsizetype step = 1; step <= count; ++step) {
        const qsizetype i = ((at + (forward ? step : -step)) % count + count) % count;
        const auto [c, m] = all.at(i);
        if (unfinishedOnly && m_data->isFinished(c, m))
            continue;
        setCurrentMessage(c, m);
        m_editor->focusTranslation(m_editor->currentModel());
        return;
    }
}

void MainWindow::done(bool andNext) {
    const int context = m_messageModel->context();
    const int message = currentMessage();
    const int model = currentModel();
    if (context < 0 || message < 0 || model < 0)
        return;
    if (andNext) {
        m_data->setFinished(context, message, model, true);
        move(true, true);
    } else {
        m_data->setFinished(context, message, model, m_data->state(context, message, model) != State::Finished);
    }
}

void MainWindow::copyFromSource() {
    const int context = m_messageModel->context();
    const int message = currentMessage();
    if (context < 0 || message < 0)
        return;
    if (m_editor->currentForm() < 0)
        m_editor->focusTranslation(currentModel());
    if (const Message *m = m_data->anyMessage(context, message))
        m_editor->setCurrentTranslation(m->sourceText);
}

void MainWindow::translationFileSettings() {
    const int model = currentModel();
    if (model < 0 || m_data->model(model)->isReadOnly())
        return;
    DataModel *m = m_data->model(model);
    TranslationSettingsDialog dialog(this);
    dialog.setSettings(QFileInfo(m->fileName()).completeBaseName(), m->language(), m->sourceLanguage());
    if (dialog.exec() != QDialog::Accepted)
        return;
    const bool changed = dialog.language() != m->language() || dialog.sourceLanguage() != m->sourceLanguage();
    m->setLanguages(dialog.language(), dialog.sourceLanguage());
    if (changed) {
        // The plural forms and the language's name follow the language.
        emit m_data->modelsChanged();
        emit m_data->modifiedChanged();
    }
}

PhraseBook *MainWindow::openPhraseBook(const QString &fileName) {
    const QString path = QFileInfo(fileName).absoluteFilePath();
    for (PhraseBook *b : std::as_const(m_phraseBooks))
        if (QFileInfo(b->fileName()).absoluteFilePath() == path)
            return b;
    auto *book = new PhraseBook(this);
    QString error;
    if (!book->load(fileName, &error)) {
        delete book;
        QMessageBox::warning(this, QString::fromLatin1(kTitle), error);
        return nullptr;
    }
    m_phraseBooks.append(book);
    connect(book, &PhraseBook::phrasesChanged, this, &MainWindow::phraseBooksChanged);
    phraseBooksChanged();
    statusBar()->showMessage(QStringLiteral("%1 phrase(s) loaded.").arg(book->phrases().size()), 2000);
    return book;
}

void MainWindow::openPhraseBookDialog() {
    const QString name = QFileDialog::getOpenFileName(
        this, QStringLiteral("Open Phrase Book"),
        QSettings().value(settingsKey("RecentlyOpenedDirectory"), QDir::currentPath()).toString(),
        QString::fromLatin1(kPhraseBookFilter));
    if (name.isEmpty())
        return;
    QSettings().setValue(settingsKey("RecentlyOpenedDirectory"), QFileInfo(name).absolutePath());
    openPhraseBook(name);
}

void MainWindow::newPhraseBook() {
    QString name = QFileDialog::getSaveFileName(
        this, QStringLiteral("Create New Phrase Book"),
        QSettings().value(settingsKey("RecentlyOpenedDirectory"), QDir::currentPath()).toString(),
        QString::fromLatin1(kPhraseBookFilter));
    if (name.isEmpty())
        return;
    if (QFileInfo(name).suffix().isEmpty())
        name += QStringLiteral(".qph");
    TranslationSettingsDialog dialog(this);
    dialog.setSettings(QFileInfo(name).completeBaseName(), QString(), QString());
    if (dialog.exec() != QDialog::Accepted)
        return;
    PhraseBook book;
    book.setLanguages(dialog.language(), dialog.sourceLanguage());
    QString error;
    if (!book.save(name, &error)) {
        QMessageBox::warning(this, QString::fromLatin1(kTitle), error);
        return;
    }
    openPhraseBook(name);
}

bool MainWindow::closePhraseBook(PhraseBook *book) {
    if (!m_phraseBooks.contains(book))
        return true;
    if (book->isModified()) {
        const auto answer =
            QMessageBox::information(this, QString::fromLatin1(kTitle),
                                     QStringLiteral("Do you want to save phrase book '%1'?").arg(book->friendlyName()),
                                     QMessageBox::Yes | QMessageBox::No | QMessageBox::Cancel);
        if (answer == QMessageBox::Cancel)
            return false;
        if (answer == QMessageBox::Yes) {
            QString error;
            if (!book->save(QString(), &error)) {
                QMessageBox::warning(this, QString::fromLatin1(kTitle), error);
                return false;
            }
        }
    }
    m_phraseBooks.removeAll(book);
    book->deleteLater();
    phraseBooksChanged();
    return true;
}

bool MainWindow::maybeSavePhraseBooks() {
    for (PhraseBook *b : std::as_const(m_phraseBooks)) {
        if (!b->isModified())
            continue;
        const auto answer =
            QMessageBox::information(this, QString::fromLatin1(kTitle),
                                     QStringLiteral("Do you want to save phrase book '%1'?").arg(b->friendlyName()),
                                     QMessageBox::Yes | QMessageBox::No | QMessageBox::Cancel);
        if (answer == QMessageBox::Cancel)
            return false;
        QString error;
        if (answer == QMessageBox::Yes && !b->save(QString(), &error)) {
            QMessageBox::warning(this, QString::fromLatin1(kTitle), error);
            return false;
        }
    }
    return true;
}

void MainWindow::editPhraseBook(PhraseBook *book) {
    PhraseBookBox box(book, this);
    box.exec();
}

void MainWindow::addToPhraseBook() {
    if (m_phraseBooks.isEmpty())
        return;
    PhraseBook *book = nullptr;
    if (m_phraseBooks.size() == 1) {
        book = m_phraseBooks.constFirst();
        if (QMessageBox::information(this, QStringLiteral("Add to phrase book"),
                                     QStringLiteral("Adding entry to phrasebook %1").arg(book->friendlyName()),
                                     QMessageBox::Ok | QMessageBox::Cancel) != QMessageBox::Ok)
            return;
    } else {
        // The books opened last first, as Qt Linguist lists them here.
        QStringList names;
        for (qsizetype i = m_phraseBooks.size() - 1; i >= 0; --i)
            names.append(m_phraseBooks.at(i)->friendlyName());
        bool ok = false;
        const QString chosen =
            QInputDialog::getItem(this, QStringLiteral("Add to phrase book"),
                                  QStringLiteral("Select phrase book to add to"), names, 0, false, &ok);
        if (!ok)
            return;
        book = m_phraseBooks.at(m_phraseBooks.size() - 1 - names.indexOf(chosen));
    }
    addToPhraseBook(book);
}

void MainWindow::addToPhraseBook(PhraseBook *book) {
    const int context = m_messageModel->context();
    const int message = currentMessage();
    const int model = currentModel();
    if (!book || context < 0 || message < 0 || model < 0)
        return;
    const Message *source = m_data->anyMessage(context, message);
    const Message *own = m_data->message(context, message, model);
    if (!source)
        return;
    const int form = std::max(m_editor->currentForm(), 0);
    book->append({source->sourceText, own ? own->translations.value(form) : QString(), QString()});
}

void MainWindow::phraseBooksChanged() {
    QList<const PhraseBook *> books;
    for (PhraseBook *b : std::as_const(m_phraseBooks))
        books.append(b);
    m_data->setPhrases(PhraseIndex(books));
    m_closeBookMenu->clear();
    m_editBookMenu->clear();
    m_printBookMenu->clear();
    for (PhraseBook *b : std::as_const(m_phraseBooks)) {
        const QString name = b->friendlyName();
        connect(m_closeBookMenu->addAction(name), &QAction::triggered, this, [this, b] { closePhraseBook(b); });
        connect(m_editBookMenu->addAction(name), &QAction::triggered, this, [this, b] { editPhraseBook(b); });
        connect(m_printBookMenu->addAction(name), &QAction::triggered, this, [this, b] { printPhraseBook(b); });
    }
    updateGuesses();
    updateActions();
}

QList<std::pair<int, int>> MainWindow::viewOrder(bool withObsolete) const {
    QList<std::pair<int, int>> all;
    for (int r = 0; r < m_contextProxy->rowCount(); ++r) {
        const int c = m_contextProxy->mapToSource(m_contextProxy->index(r, 0)).row();
        for (int m : messageOrder(c))
            if (withObsolete || !m_data->isObsolete(c, m))
                all.append({c, m});
    }
    return all;
}

FindDialog *MainWindow::findDialog() {
    if (!m_findDialog) {
        m_findDialog = new FindDialog(this);
        connect(m_findDialog, &FindDialog::findNext, this, [this] {
            m_findOptions = m_findDialog->options();
            updateActions();
            find(true);
        });
    }
    return m_findDialog;
}

bool MainWindow::findMatches(int context, int message, const FindOptions &options) const {
    if (options.status == FindOptions::Finished && !m_data->isFinished(context, message))
        return false;
    if (options.status == FindOptions::Unfinished && m_data->isFinished(context, message))
        return false;
    const Message *any = m_data->anyMessage(context, message);
    if (!any)
        return false;
    if (options.sourceTexts && options.matches(any->sourceText))
        return true;
    if (options.comments && (options.matches(any->comment) || options.matches(any->extraComment)))
        return true;
    for (int model = 0; model < m_data->modelCount(); ++model) {
        const Message *m = m_data->message(context, message, model);
        if (!m)
            continue;
        if (options.comments && options.matches(m->translatorComment))
            return true;
        if (options.translations)
            for (const QString &t : m->translations)
                if (options.matches(t))
                    return true;
    }
    return false;
}

bool MainWindow::find(bool forward) {
    const FindOptions &o = m_findOptions;
    if (o.text.isEmpty())
        return false;
    const QList<std::pair<int, int>> all = viewOrder(!o.skipObsolete);
    const qsizetype count = all.size();
    const qsizetype at = all.indexOf(std::pair<int, int>{m_messageModel->context(), currentMessage()});
    for (qsizetype step = 1; step <= count; ++step) {
        qsizetype i;
        bool wrapped;
        if (at < 0) {
            i = forward ? step - 1 : count - step;
            wrapped = false;
        } else {
            const qsizetype raw = forward ? at + step : at - step;
            wrapped = raw < 0 || raw >= count;
            i = (raw % count + count) % count;
        }
        const auto [c, m] = all.at(i);
        if (!findMatches(c, m, o))
            continue;
        setCurrentMessage(c, m);
        if (m_findDialog)
            m_findDialog->hide();
        if (wrapped)
            statusBar()->showMessage(QStringLiteral("Search wrapped."), 2000);
        return true;
    }
    QMessageBox::warning(m_findDialog && m_findDialog->isVisible() ? static_cast<QWidget *>(m_findDialog) : this,
                         QString::fromLatin1(kTitle), QStringLiteral("Cannot find the string '%1'.").arg(o.text));
    return false;
}

TranslateDialog *MainWindow::translateDialog() {
    if (!m_translateDialog) {
        m_translateDialog = new TranslateDialog(this);
        connect(m_translateDialog, &TranslateDialog::findNext, this, &MainWindow::translateFindNext);
        connect(m_translateDialog, &TranslateDialog::translate, this, &MainWindow::translateCurrent);
        connect(m_translateDialog, &TranslateDialog::translateAll, this, [this] {
            const int n = translateAll();
            QMessageBox::information(m_translateDialog,
                                     QStringLiteral("Translate - %1").arg(QString::fromLatin1(kTitle)),
                                     QStringLiteral("Translated %1 entry(s)").arg(n));
        });
        // Another text to look for starts at the top again.
        connect(m_translateDialog->findWhat(), &QLineEdit::textChanged, this, [this] { m_translateAt = {-1, -1}; });
    }
    return m_translateDialog;
}

bool MainWindow::translateMatches(int context, int message) const {
    const int model = currentModel();
    if (!m_translateDialog || model < 0 || !m_data->message(context, message, model))
        return false;
    const Message *any = m_data->anyMessage(context, message);
    return any &&
           any->sourceText.compare(m_translateDialog->findText(),
                                   m_translateDialog->matchCase() ? Qt::CaseSensitive : Qt::CaseInsensitive) == 0;
}

void MainWindow::applyTranslation(int context, int message) {
    const int model = currentModel();
    m_data->setTranslation(context, message, model, 0, m_translateDialog->translation());
    m_data->setFinished(context, message, model, m_translateDialog->markFinished());
}

bool MainWindow::translateFindNext() {
    if (!m_translateDialog || m_translateDialog->findText().isEmpty())
        return false;
    for (int round = 0; round < 2; ++round) {
        const QList<std::pair<int, int>> all = viewOrder(false);
        const qsizetype from = m_translateAt.first < 0 ? 0 : all.indexOf(m_translateAt) + 1;
        for (qsizetype i = from; i < all.size(); ++i) {
            const auto [c, m] = all.at(i);
            if (!translateMatches(c, m))
                continue;
            m_translateAt = {c, m};
            setCurrentMessage(c, m);
            return true;
        }
        if (round == 1 || m_translateAt.first < 0)
            break;
        if (QMessageBox::question(
                m_translateDialog, QStringLiteral("Translate - %1").arg(QString::fromLatin1(kTitle)),
                QStringLiteral("No more occurrences of '%1'. Start over?").arg(m_translateDialog->findText()),
                QMessageBox::Yes | QMessageBox::No) != QMessageBox::Yes)
            break;
        m_translateAt = {-1, -1};
    }
    return false;
}

void MainWindow::translateCurrent() {
    const int model = currentModel();
    if (!m_translateDialog || model < 0 || m_data->model(model)->isReadOnly())
        return;
    if (m_translateAt.first >= 0 && translateMatches(m_translateAt.first, m_translateAt.second))
        applyTranslation(m_translateAt.first, m_translateAt.second);
    translateFindNext();
}

int MainWindow::translateAll() {
    const int model = currentModel();
    if (!m_translateDialog || model < 0 || m_data->model(model)->isReadOnly())
        return 0;
    int n = 0;
    for (const auto &[c, m] : viewOrder(false)) {
        if (!translateMatches(c, m))
            continue;
        applyTranslation(c, m);
        ++n;
    }
    return n;
}

BatchTranslationDialog *MainWindow::batchTranslationDialog() {
    if (!m_batchDialog) {
        m_batchDialog = new BatchTranslationDialog(this);
        connect(m_batchDialog, &BatchTranslationDialog::run, this, [this] {
            const int n = batchTranslate();
            QMessageBox::information(m_batchDialog, QStringLiteral("Linguist batch translator"),
                                     QStringLiteral("Batch translated %1 entries").arg(n));
        });
    }
    return m_batchDialog;
}

int MainWindow::batchTranslate() {
    const int model = currentModel();
    if (!m_batchDialog || model < 0 || m_data->model(model)->isReadOnly())
        return 0;
    // The first translation of each source text, the first book first.
    QHash<QString, QString> targets;
    for (const PhraseBook *book : m_batchDialog->phraseBooks())
        for (const Phrase &p : book->phrases())
            if (!targets.contains(p.source))
                targets.insert(p.source, p.target);
    int n = 0;
    const QList<MultiDataModel::MultiContext> &contexts = m_data->contexts();
    for (int c = 0; c < int(contexts.size()); ++c) {
        for (int i = 0; i < int(contexts.at(c).messages.size()); ++i) {
            const Message *m = m_data->message(c, i, model);
            if (!m || m->plural || m->type == Message::Type::Obsolete || m->type == Message::Type::Vanished)
                continue;
            if (m->type == Message::Type::Finished && !m_batchDialog->translateFinished())
                continue;
            if (!m->isTranslationEmpty() && !m_batchDialog->retranslate())
                continue;
            const auto it = targets.constFind(m->sourceText);
            if (it == targets.constEnd())
                continue;
            m_data->setTranslation(c, i, model, 0, it.value());
            m_data->setFinished(c, i, model, m_batchDialog->markFinished());
            ++n;
        }
    }
    return n;
}

StatisticsDialog *MainWindow::statisticsDialog() {
    if (!m_statisticsDialog) {
        m_statisticsDialog = new StatisticsDialog(this);
        for (auto signal : {&MultiDataModel::modelsChanged, &MultiDataModel::checksChanged})
            connect(m_data, signal, this, &MainWindow::updateStatistics);
        connect(m_data, &MultiDataModel::messageChanged, this, &MainWindow::updateStatistics);
    }
    return m_statisticsDialog;
}

void MainWindow::updateStatistics() {
    if (m_statisticsDialog && m_statisticsDialog->isVisible())
        m_statisticsDialog->setStatistics(m_data->statistics());
}

} // namespace NtLinguistApp
