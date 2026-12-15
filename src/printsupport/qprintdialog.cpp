// MIT License - see LICENSE
#include <QtPrintSupport/qprintdialog.h>
#include <QtPrintSupport/qprinterinfo.h>

#include "qprintdialog_p.h"

#include <QtCore/qdir.h>
#include <QtCore/qfileinfo.h>
#include <QtWidgets/qboxlayout.h>
#include <QtWidgets/qcheckbox.h>
#include <QtWidgets/qcombobox.h>
#include <QtWidgets/qdialogbuttonbox.h>
#include <QtWidgets/qfiledialog.h>
#include <QtWidgets/qformlayout.h>
#include <QtWidgets/qgridlayout.h>
#include <QtWidgets/qgroupbox.h>
#include <QtWidgets/qlabel.h>
#include <QtWidgets/qlineedit.h>
#include <QtWidgets/qpushbutton.h>
#include <QtWidgets/qradiobutton.h>
#include <QtWidgets/qspinbox.h>
#include <QtWidgets/qtabbar.h>
#include <QtWidgets/qtabwidget.h>

namespace QtPrivate {

QList<QPageSize> commonPageSizes() {
    QList<QPageSize> sizes;
    for (QPageSize::PageSizeId id :
         {QPageSize::A4, QPageSize::Letter, QPageSize::Legal, QPageSize::A3, QPageSize::A5, QPageSize::A6,
          QPageSize::B4, QPageSize::B5, QPageSize::Executive, QPageSize::Tabloid, QPageSize::Ledger,
          QPageSize::EnvelopeDL, QPageSize::EnvelopeC5, QPageSize::Envelope10})
        sizes << QPageSize(id);
    return sizes;
}

void fillPageSizes(QComboBox *combo, const QList<QPageSize> &sizes, const QPageSize &current) {
    combo->clear();
    int selected = -1;
    for (const QPageSize &size : sizes) {
        if (current.isValid() && size.isEquivalentTo(current))
            selected = combo->count();
        combo->addItem(size.name());
    }
    if (selected < 0 && current.isValid()) {
        selected = combo->count();
        combo->addItem(current.name());
    }
    combo->setCurrentIndex(selected < 0 ? 0 : selected);
}

} // namespace QtPrivate

namespace {

// The entry of the printer list that writes a PDF file instead of printing.
const QString kPrintToFile = QStringLiteral("\x01pdf");

} // namespace

struct QPrintDialog::Data {
    QComboBox *printers = nullptr;
    QLabel *description = nullptr;
    QLabel *location = nullptr;
    QLineEdit *file = nullptr;
    QPushButton *browse = nullptr;
    QWidget *fileRow = nullptr;
    QLabel *fileLabel = nullptr;
    QGroupBox *pageGroup = nullptr;
    QComboBox *pageSize = nullptr;
    QComboBox *orientation = nullptr;
    QRadioButton *allPages = nullptr;
    QRadioButton *pageRange = nullptr;
    QRadioButton *selection = nullptr;
    QRadioButton *currentPage = nullptr;
    QSpinBox *from = nullptr;
    QSpinBox *to = nullptr;
    QSpinBox *copies = nullptr;
    QCheckBox *collate = nullptr;
    QCheckBox *reverse = nullptr;
    QComboBox *color = nullptr;
    QComboBox *duplex = nullptr;
    QTabWidget *tabs = nullptr;
    QWidget *general = nullptr;
    QDialogButtonBox *buttons = nullptr;
    QList<QPageSize> sizes;
};

/*!
    \class QPrintDialog
    \inmodule NtPrintSupport
    \since 6.2
    \brief The QPrintDialog class provides a dialog for specifying the printer's configuration.

    The dialog lets the user choose a printer, or a PDF file, the page size
    and orientation, the pages to print, the number of copies, and the color
    and duplex modes. When the user accepts it, the choices are written to
    the printer:

    \code
    QPrinter printer;
    QPrintDialog dialog(&printer, window);
    dialog.setWindowTitle("Print Document");
    if (editor->textCursor().hasSelection())
        dialog.setOption(QAbstractPrintDialog::PrintSelection);
    if (dialog.exec() == QDialog::Accepted)
        editor->print(&printer);
    \endcode

    The controls are filled from the printer when the dialog is shown.
    Choosing another printer offers its page sizes, color modes and duplex
    modes, as QPrinterInfo describes them.

    \differences
    The dialog is always drawn by Nt; there are no native dialogs and no
    printer properties of the driver's own. The texts are not translated.
    \enddifferences

    \sa QPrinter, QPageSetupDialog, QPrintPreviewDialog
*/

/*!
    Constructs a print dialog with the given \a parent that edits the
    settings of \a printer.
*/
QPrintDialog::QPrintDialog(QPrinter *printer, QWidget *parent)
    : QAbstractPrintDialog(printer, parent), m_d(std::make_unique<Data>()) {
    init();
}

/*!
    Constructs a print dialog with the given \a parent that edits the
    settings of a printer of its own, for the default printer.

    \sa printer()
*/
QPrintDialog::QPrintDialog(QWidget *parent)
    : QAbstractPrintDialog(new QPrinter, parent), m_d(std::make_unique<Data>()) {
    m_ownPrinter.reset(printer());
    init();
}

/*!
    Destroys the dialog.
*/
QPrintDialog::~QPrintDialog() = default;

void QPrintDialog::init() {
    setWindowTitle(QStringLiteral("Print"));
    Data &d = *m_d;

    d.general = new QWidget;
    auto *generalLayout = new QVBoxLayout(d.general);

    auto *printerGroup = new QGroupBox(QStringLiteral("Printer"));
    auto *printerForm = new QFormLayout(printerGroup);
    d.printers = new QComboBox;
    printerForm->addRow(QStringLiteral("Name:"), d.printers);
    d.description = new QLabel;
    printerForm->addRow(QStringLiteral("Type:"), d.description);
    d.location = new QLabel;
    printerForm->addRow(QStringLiteral("Location:"), d.location);
    d.fileRow = new QWidget;
    auto *fileLayout = new QHBoxLayout(d.fileRow);
    fileLayout->setContentsMargins(0, 0, 0, 0);
    d.file = new QLineEdit;
    d.browse = new QPushButton(QStringLiteral("..."));
    fileLayout->addWidget(d.file, 1);
    fileLayout->addWidget(d.browse);
    d.fileLabel = new QLabel(QStringLiteral("Output file:"));
    d.fileLabel->setBuddy(d.file);
    printerForm->addRow(d.fileLabel, d.fileRow);
    generalLayout->addWidget(printerGroup);

    auto *row = new QHBoxLayout;
    auto *rangeGroup = new QGroupBox(QStringLiteral("Print range"));
    auto *rangeLayout = new QGridLayout(rangeGroup);
    d.allPages = new QRadioButton(QStringLiteral("All"));
    d.pageRange = new QRadioButton(QStringLiteral("Pages from"));
    d.from = new QSpinBox;
    d.to = new QSpinBox;
    d.selection = new QRadioButton(QStringLiteral("Selection"));
    d.currentPage = new QRadioButton(QStringLiteral("Current page"));
    rangeLayout->addWidget(d.allPages, 0, 0, 1, 4);
    rangeLayout->addWidget(d.pageRange, 1, 0);
    rangeLayout->addWidget(d.from, 1, 1);
    rangeLayout->addWidget(new QLabel(QStringLiteral("to")), 1, 2);
    rangeLayout->addWidget(d.to, 1, 3);
    rangeLayout->addWidget(d.selection, 2, 0, 1, 4);
    rangeLayout->addWidget(d.currentPage, 3, 0, 1, 4);
    row->addWidget(rangeGroup);

    auto *copiesGroup = new QGroupBox(QStringLiteral("Copies"));
    auto *copiesForm = new QFormLayout(copiesGroup);
    d.copies = new QSpinBox;
    d.copies->setRange(1, 999);
    copiesForm->addRow(QStringLiteral("Number of copies:"), d.copies);
    d.collate = new QCheckBox(QStringLiteral("Collate"));
    copiesForm->addRow(d.collate);
    d.reverse = new QCheckBox(QStringLiteral("Reverse"));
    copiesForm->addRow(d.reverse);
    row->addWidget(copiesGroup);
    generalLayout->addLayout(row);

    auto *bottom = new QHBoxLayout;
    d.pageGroup = new QGroupBox(QStringLiteral("Page"));
    auto *pageForm = new QFormLayout(d.pageGroup);
    d.pageSize = new QComboBox;
    pageForm->addRow(QStringLiteral("Paper size:"), d.pageSize);
    d.orientation = new QComboBox;
    d.orientation->addItem(QStringLiteral("Portrait"));
    d.orientation->addItem(QStringLiteral("Landscape"));
    pageForm->addRow(QStringLiteral("Orientation:"), d.orientation);
    bottom->addWidget(d.pageGroup);

    auto *optionsGroup = new QGroupBox(QStringLiteral("Options"));
    auto *optionsForm = new QFormLayout(optionsGroup);
    d.color = new QComboBox;
    d.color->addItem(QStringLiteral("Color"));
    d.color->addItem(QStringLiteral("Grayscale"));
    optionsForm->addRow(QStringLiteral("Color mode:"), d.color);
    d.duplex = new QComboBox;
    d.duplex->addItem(QStringLiteral("None"));
    d.duplex->addItem(QStringLiteral("Long side"));
    d.duplex->addItem(QStringLiteral("Short side"));
    optionsForm->addRow(QStringLiteral("Two-sided:"), d.duplex);
    bottom->addWidget(optionsGroup);
    generalLayout->addLayout(bottom);

    d.tabs = new QTabWidget;
    d.tabs->addTab(d.general, QStringLiteral("General"));

    d.buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    d.buttons->button(QDialogButtonBox::Ok)->setText(QStringLiteral("Print"));
    auto *layout = new QVBoxLayout(this);
    layout->addWidget(d.tabs);
    layout->addWidget(d.buttons);

    connect(d.buttons, &QDialogButtonBox::accepted, this, &QPrintDialog::accept);
    connect(d.buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(d.printers, &QComboBox::currentIndexChanged, this, [this](int) { updateControls(); });
    connect(d.pageRange, &QAbstractButton::toggled, this, [this](bool) { updateControls(); });
    connect(d.copies, &QSpinBox::valueChanged, this, [this](int) { updateControls(); });
    connect(d.from, &QSpinBox::valueChanged, this, [this](int value) {
        if (m_d->to->value() < value)
            m_d->to->setValue(value);
    });
    connect(d.to, &QSpinBox::valueChanged, this, [this](int value) {
        if (m_d->from->value() > value)
            m_d->from->setValue(value);
    });
    connect(d.browse, &QAbstractButton::clicked, this, [this] {
        const QString name = QFileDialog::getSaveFileName(this, QStringLiteral("Print To File"), m_d->file->text(),
                                                          QStringLiteral("PDF files (*.pdf)"));
        if (!name.isEmpty())
            m_d->file->setText(name);
    });
    readPrinter();
}

// Fills the controls from the printer.
void QPrintDialog::readPrinter() {
    Data &d = *m_d;
    QPrinter *p = printer();
    const bool blocked = d.printers->blockSignals(true);
    d.printers->clear();
    for (const QPrinterInfo &info : QPrinterInfo::availablePrinters())
        d.printers->addItem(info.description() == info.printerName()
                                ? info.printerName()
                                : info.printerName() + QStringLiteral(" (") + info.description() + QLatin1Char(')'),
                            info.printerName());
    if (testOption(PrintToFile) || d.printers->count() == 0)
        d.printers->addItem(QStringLiteral("Print to File (PDF)"), kPrintToFile);
    int index = -1;
    if (p && (p->outputFormat() == QPrinter::PdfFormat || !p->outputFileName().isEmpty()))
        index = d.printers->findData(kPrintToFile);
    else if (p)
        index = d.printers->findData(p->printerName());
    d.printers->setCurrentIndex(index < 0 ? 0 : index);
    d.printers->blockSignals(blocked);

    QString file = p ? p->outputFileName() : QString();
    if (file.isEmpty()) {
        const QString base = p && !p->docName().isEmpty() ? p->docName() : QStringLiteral("print");
        file = QDir::homePath() + QLatin1Char('/') + base + QStringLiteral(".pdf");
    }
    d.file->setText(file);

    if (p) {
        d.orientation->setCurrentIndex(p->pageLayout().orientation() == QPageLayout::Landscape ? 1 : 0);
        d.copies->setValue(p->copyCount());
        d.collate->setChecked(p->collateCopies());
        d.reverse->setChecked(p->pageOrder() == QPrinter::LastPageFirst);
        d.color->setCurrentIndex(p->colorMode() == QPrinter::GrayScale ? 1 : 0);
        const QPrinter::DuplexMode duplex = p->duplex();
        d.duplex->setCurrentIndex(duplex == QPrinter::DuplexShortSide ? 2 : duplex == QPrinter::DuplexNone ? 0 : 1);
    }
    d.from->setRange(minPage(), maxPage());
    d.to->setRange(minPage(), maxPage());
    d.from->setValue(fromPage() > 0 ? fromPage() : minPage());
    d.to->setValue(toPage() > 0 ? toPage() : maxPage());
    switch (printRange()) {
    case PageRange:
        d.pageRange->setChecked(true);
        break;
    case Selection:
        d.selection->setChecked(true);
        break;
    case CurrentPage:
        d.currentPage->setChecked(true);
        break;
    case AllPages:
        d.allPages->setChecked(true);
        break;
    }
    updateControls();
}

// Shows, enables and fills the controls that depend on the options and on the chosen printer.
void QPrintDialog::updateControls() {
    Data &d = *m_d;
    const bool toFile = d.printers->currentData().toString() == kPrintToFile;
    const QPrinterInfo info = toFile ? QPrinterInfo() : QPrinterInfo::printerInfo(d.printers->currentData().toString());
    d.description->setText(toFile                          ? QStringLiteral("PDF file")
                           : info.makeAndModel().isEmpty() ? info.description()
                                                           : info.makeAndModel());
    d.location->setText(info.location());
    d.fileRow->setVisible(toFile);
    d.fileLabel->setVisible(toFile);

    QPageSize current = printer() ? printer()->pageLayout().pageSize() : QPageSize(QPageSize::A4);
    if (d.pageSize->currentIndex() >= 0 && d.pageSize->currentIndex() < d.sizes.size())
        current = d.sizes.at(d.pageSize->currentIndex());
    d.sizes = info.supportedPageSizes().isEmpty() ? QtPrivate::commonPageSizes() : info.supportedPageSizes();
    if (current.isValid()) {
        bool known = false;
        for (const QPageSize &size : d.sizes)
            known = known || size.isEquivalentTo(current);
        if (!known)
            d.sizes << current;
    }
    QtPrivate::fillPageSizes(d.pageSize, d.sizes, current);
    d.pageGroup->setVisible(testOption(PrintShowPageSize));

    const QList<QPrinter::ColorMode> colors = info.supportedColorModes();
    d.color->setEnabled(!toFile && (colors.isEmpty() || colors.contains(QPrinter::Color)));
    if (!toFile && !colors.isEmpty() && !colors.contains(QPrinter::Color))
        d.color->setCurrentIndex(1);
    const QList<QPrinter::DuplexMode> duplexes = info.supportedDuplexModes();
    d.duplex->setEnabled(!toFile &&
                         (duplexes.contains(QPrinter::DuplexLongSide) || duplexes.contains(QPrinter::DuplexShortSide)));
    if (!d.duplex->isEnabled())
        d.duplex->setCurrentIndex(0);

    d.pageRange->setEnabled(testOption(PrintPageRange));
    d.selection->setEnabled(testOption(PrintSelection));
    d.currentPage->setEnabled(testOption(PrintCurrentPage));
    d.selection->setVisible(testOption(PrintSelection));
    d.currentPage->setVisible(testOption(PrintCurrentPage));
    if (!d.pageRange->isEnabled() && d.pageRange->isChecked())
        d.allPages->setChecked(true);
    if (!d.selection->isEnabled() && d.selection->isChecked())
        d.allPages->setChecked(true);
    if (!d.currentPage->isEnabled() && d.currentPage->isChecked())
        d.allPages->setChecked(true);
    d.from->setEnabled(d.pageRange->isChecked());
    d.to->setEnabled(d.pageRange->isChecked());
    d.collate->setEnabled(testOption(PrintCollateCopies) && d.copies->value() > 1);

    const QList<QWidget *> tabs = optionTabs();
    for (QWidget *tab : tabs)
        if (d.tabs->indexOf(tab) < 0)
            d.tabs->addTab(tab, tab->windowTitle().isEmpty() ? QStringLiteral("Options") : tab->windowTitle());
    d.tabs->tabBar()->setVisible(d.tabs->count() > 1);
}

/*!
    \internal
*/
void QPrintDialog::optionsChanged() {
    if (m_d)
        readPrinter();
}

// Writes the choices of the controls to the printer.
void QPrintDialog::writePrinter() {
    QPrinter *p = printer();
    if (!p)
        return;
    Data &d = *m_d;
    const QString chosen = d.printers->currentData().toString();
    if (chosen == kPrintToFile) {
        p->setOutputFileName(d.file->text());
        p->setOutputFormat(QPrinter::PdfFormat);
    } else {
        p->setOutputFileName(QString());
        p->setPrinterName(chosen);
    }
    const int size = d.pageSize->currentIndex();
    if (size >= 0 && size < d.sizes.size())
        p->setPageSize(d.sizes.at(size));
    p->setPageOrientation(d.orientation->currentIndex() == 1 ? QPageLayout::Landscape : QPageLayout::Portrait);
    p->setCopyCount(d.copies->value());
    p->setCollateCopies(d.collate->isChecked());
    p->setPageOrder(d.reverse->isChecked() ? QPrinter::LastPageFirst : QPrinter::FirstPageFirst);
    p->setColorMode(d.color->currentIndex() == 1 ? QPrinter::GrayScale : QPrinter::Color);
    const int duplex = d.duplex->currentIndex();
    p->setDuplex(duplex == 2   ? QPrinter::DuplexShortSide
                 : duplex == 1 ? QPrinter::DuplexLongSide
                               : QPrinter::DuplexNone);
    if (d.pageRange->isChecked()) {
        p->setPrintRange(QPrinter::PageRange);
        p->setFromTo(d.from->value(), d.to->value());
    } else {
        p->setPrintRange(d.selection->isChecked()     ? QPrinter::Selection
                         : d.currentPage->isChecked() ? QPrinter::CurrentPage
                                                      : QPrinter::AllPages);
        p->setFromTo(0, 0);
    }
}

/*!
    \reimp

    Fills the controls from the printer and shows the dialog modally.
    Returns QDialog::Accepted if the user printed.
*/
int QPrintDialog::exec() {
    readPrinter();
    return QDialog::exec();
}

/*!
    \reimp

    Accepts the dialog, unless it prints to a file and no file name is
    given.
*/
void QPrintDialog::accept() {
    if (m_d->printers->currentData().toString() == kPrintToFile && m_d->file->text().trimmed().isEmpty()) {
        m_d->file->setFocus();
        return;
    }
    QDialog::accept();
}

/*!
    \reimp

    Closes the dialog with \a result. If it is QDialog::Accepted, the choices
    are written to the printer and accepted() is emitted first.
*/
void QPrintDialog::done(int result) {
    if (result == Accepted) {
        writePrinter();
        emit accepted(printer());
    }
    QDialog::done(result);
    if (m_receiver) {
        disconnect(this, SIGNAL(accepted(QPrinter *)), m_receiver, m_member.constData());
        m_receiver = nullptr;
        m_member.clear();
    }
}

/*!
    \reimp

    Fills the controls from the printer when the dialog is shown with
    \a visible \c true.
*/
void QPrintDialog::setVisible(bool visible) {
    if (visible && !isVisible())
        readPrinter();
    QDialog::setVisible(visible);
}

/*!
    \overload

    Shows the dialog modally to its window and returns at once. When the
    user accepts it, the slot \a member of \a receiver is called with the
    printer. The connection is removed when the dialog closes.
*/
void QPrintDialog::open(QObject *receiver, const char *member) {
    if (receiver && member) {
        connect(this, SIGNAL(accepted(QPrinter *)), receiver, member);
        m_receiver = receiver;
        m_member = member;
    }
    QDialog::open();
}

#include "moc_qprintdialog.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
