// MIT License - see LICENSE
#include <QtPrintSupport/qprintpreviewdialog.h>

#include <QtPrintSupport/qpagesetupdialog.h>
#include <QtPrintSupport/qprintdialog.h>
#include <QtPrintSupport/qprintpreviewwidget.h>

#include <QtGui/qaction.h>
#include <QtGui/qactiongroup.h>
#include <QtWidgets/qboxlayout.h>
#include <QtWidgets/qlabel.h>
#include <QtWidgets/qspinbox.h>
#include <QtWidgets/qtoolbar.h>

struct QPrintPreviewDialog::Data {
    QPrinter *printer = nullptr;
    QPrintPreviewWidget *preview = nullptr;
    QToolBar *toolBar = nullptr;
    QLabel *zoom = nullptr;
    QSpinBox *page = nullptr;
    QLabel *pageCount = nullptr;
    QAction *fitWidth = nullptr;
    QAction *fitPage = nullptr;
    QAction *portrait = nullptr;
    QAction *landscape = nullptr;
    QAction *single = nullptr;
    QAction *facing = nullptr;
    QAction *all = nullptr;
    QAction *first = nullptr;
    QAction *previous = nullptr;
    QAction *next = nullptr;
    QAction *last = nullptr;
    bool updating = false;
    bool initialized = false;
};

/*!
    \class QPrintPreviewDialog
    \inmodule NtPrintSupport
    \since 6.2
    \brief The QPrintPreviewDialog class provides a dialog for previewing and configuring page layouts for printer output.

    The dialog shows a QPrintPreviewWidget with a tool bar to zoom, to turn
    the pages, to change the orientation and the arrangement of the pages, to
    set up the page and to print. Connect paintRequested() to the code that
    paints the document, as for printing:

    \code
    QPrintPreviewDialog dialog(&printer, window);
    QObject::connect(&dialog, &QPrintPreviewDialog::paintRequested, editor,
                     [editor](QPrinter *printer) { editor->print(printer); });
    dialog.exec();
    \endcode

    Print shows a QPrintDialog, then paints the document on the printer and
    accepts the dialog.

    \differences
    The tool bar has text, not icons, and its texts are not translated. See
    QPrintPreviewWidget for how the pages are previewed.
    \enddifferences

    \sa QPrintPreviewWidget, QPrintDialog, QPrinter
*/

/*!
    Constructs a preview dialog with the given \a parent and window \a flags,
    with a printer of its own for the default printer.
*/
QPrintPreviewDialog::QPrintPreviewDialog(QWidget *parent, Qt::WindowFlags flags)
    : QDialog(parent, flags), m_d(std::make_unique<Data>()), m_ownPrinter(std::make_unique<QPrinter>()) {
    init(m_ownPrinter.get());
}

/*!
    Constructs a preview dialog with the given \a parent and window \a flags
    of the document painted on \a printer.
*/
QPrintPreviewDialog::QPrintPreviewDialog(QPrinter *printer, QWidget *parent, Qt::WindowFlags flags)
    : QDialog(parent, flags), m_d(std::make_unique<Data>()) {
    init(printer);
}

/*!
    Destroys the dialog.
*/
QPrintPreviewDialog::~QPrintPreviewDialog() = default;

void QPrintPreviewDialog::init(QPrinter *printer) {
    setWindowTitle(QStringLiteral("Print Preview"));
    resize(960, 820);
    Data &d = *m_d;
    d.printer = printer;
    d.preview = new QPrintPreviewWidget(printer);
    d.toolBar = new QToolBar;

    d.fitWidth = d.toolBar->addAction(QStringLiteral("Fit width"), [this] { m_d->preview->fitToWidth(); });
    d.fitPage = d.toolBar->addAction(QStringLiteral("Fit page"), [this] { m_d->preview->fitInView(); });
    d.fitWidth->setCheckable(true);
    d.fitPage->setCheckable(true);
    auto *fitGroup = new QActionGroup(this);
    fitGroup->addAction(d.fitWidth);
    fitGroup->addAction(d.fitPage);
    d.toolBar->addAction(QStringLiteral("\u2212"), [this] { m_d->preview->zoomOut(); });
    d.zoom = new QLabel;
    d.zoom->setMinimumWidth(48);
    d.zoom->setAlignment(Qt::AlignCenter);
    d.toolBar->addWidget(d.zoom);
    d.toolBar->addAction(QStringLiteral("+"), [this] { m_d->preview->zoomIn(); });
    d.toolBar->addSeparator();

    d.portrait = d.toolBar->addAction(QStringLiteral("Portrait"), [this] { m_d->preview->setPortraitOrientation(); });
    d.landscape =
        d.toolBar->addAction(QStringLiteral("Landscape"), [this] { m_d->preview->setLandscapeOrientation(); });
    d.portrait->setCheckable(true);
    d.landscape->setCheckable(true);
    auto *orientationGroup = new QActionGroup(this);
    orientationGroup->addAction(d.portrait);
    orientationGroup->addAction(d.landscape);
    d.toolBar->addSeparator();

    d.first = d.toolBar->addAction(QStringLiteral("|<"), [this] { m_d->preview->setCurrentPage(1); });
    d.previous = d.toolBar->addAction(QStringLiteral("<"),
                                      [this] { m_d->preview->setCurrentPage(m_d->preview->currentPage() - 1); });
    d.page = new QSpinBox;
    d.toolBar->addWidget(d.page);
    d.pageCount = new QLabel;
    d.toolBar->addWidget(d.pageCount);
    d.next = d.toolBar->addAction(QStringLiteral(">"),
                                  [this] { m_d->preview->setCurrentPage(m_d->preview->currentPage() + 1); });
    d.last =
        d.toolBar->addAction(QStringLiteral(">|"), [this] { m_d->preview->setCurrentPage(m_d->preview->pageCount()); });
    d.toolBar->addSeparator();

    d.single = d.toolBar->addAction(QStringLiteral("Single"), [this] { m_d->preview->setSinglePageViewMode(); });
    d.facing = d.toolBar->addAction(QStringLiteral("Facing"), [this] { m_d->preview->setFacingPagesViewMode(); });
    d.all = d.toolBar->addAction(QStringLiteral("All"), [this] { m_d->preview->setAllPagesViewMode(); });
    for (QAction *action : {d.single, d.facing, d.all})
        action->setCheckable(true);
    auto *viewGroup = new QActionGroup(this);
    viewGroup->addAction(d.single);
    viewGroup->addAction(d.facing);
    viewGroup->addAction(d.all);
    d.toolBar->addSeparator();

    d.toolBar->addAction(QStringLiteral("Page setup..."), [this] {
        QPageSetupDialog dialog(m_d->printer, this);
        if (dialog.exec() == Accepted)
            m_d->preview->updatePreview();
    });
    d.toolBar->addAction(QStringLiteral("Print..."), [this] {
        QPrintDialog dialog(m_d->printer, this);
        if (dialog.exec() != Accepted)
            return;
        m_d->preview->print();
        accept();
    });

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    layout->addWidget(d.toolBar);
    layout->addWidget(d.preview, 1);

    connect(d.preview, &QPrintPreviewWidget::paintRequested, this,
            [this](QPrinter *target) { emit paintRequested(target); });
    connect(d.preview, &QPrintPreviewWidget::previewChanged, this, [this] { updateNavigation(); });
    connect(d.page, &QSpinBox::valueChanged, this, [this](int page) {
        if (!m_d->updating)
            m_d->preview->setCurrentPage(page);
    });
    updateNavigation();
}

// Brings the tool bar up to date with the preview.
void QPrintPreviewDialog::updateNavigation() {
    Data &d = *m_d;
    QPrintPreviewWidget *preview = d.preview;
    d.updating = true;
    const int count = preview->pageCount();
    const int current = preview->currentPage();
    d.page->setRange(count > 0 ? 1 : 0, count);
    d.page->setValue(current);
    d.pageCount->setText(QStringLiteral(" / ") + QString::number(count) + QLatin1Char(' '));
    d.zoom->setText(QString::number(qRound(preview->zoomFactor() * 100)) + QLatin1Char('%'));
    d.first->setEnabled(current > 1);
    d.previous->setEnabled(current > 1);
    d.next->setEnabled(current < count);
    d.last->setEnabled(current < count);
    d.fitWidth->setChecked(preview->zoomMode() == QPrintPreviewWidget::FitToWidth);
    d.fitPage->setChecked(preview->zoomMode() == QPrintPreviewWidget::FitInView);
    if (preview->zoomMode() == QPrintPreviewWidget::CustomZoom) {
        d.fitWidth->setChecked(false);
        d.fitPage->setChecked(false);
    }
    (preview->orientation() == QPageLayout::Landscape ? d.landscape : d.portrait)->setChecked(true);
    (preview->viewMode() == QPrintPreviewWidget::AllPagesView      ? d.all
     : preview->viewMode() == QPrintPreviewWidget::FacingPagesView ? d.facing
                                                                   : d.single)
        ->setChecked(true);
    d.updating = false;
}

/*!
    \overload

    Shows the dialog modally to its window and returns at once. When it
    closes, the slot \a member of \a receiver is called with its result. The
    connection is removed then.
*/
void QPrintPreviewDialog::open(QObject *receiver, const char *member) {
    if (receiver && member) {
        connect(this, SIGNAL(finished(int)), receiver, member);
        m_receiver = receiver;
        m_member = member;
    }
    QDialog::open();
}

/*!
    Returns the printer the document is previewed and printed on.
*/
QPrinter *QPrintPreviewDialog::printer() { return m_d->printer; }

/*!
    \reimp

    Shows the dialog if \a visible is \c true, and hides it otherwise. The
    preview asks for the pages the first time the dialog is shown.
*/
void QPrintPreviewDialog::setVisible(bool visible) {
    QDialog::setVisible(visible);
    if (visible && !m_d->initialized) {
        m_d->initialized = true;
        m_d->preview->updatePreview();
    }
}

/*!
    \reimp

    Closes the dialog with \a result.
*/
void QPrintPreviewDialog::done(int result) {
    QDialog::done(result);
    if (m_receiver) {
        disconnect(this, SIGNAL(finished(int)), m_receiver, m_member.constData());
        m_receiver = nullptr;
        m_member.clear();
    }
}

#include "moc_qprintpreviewdialog.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
