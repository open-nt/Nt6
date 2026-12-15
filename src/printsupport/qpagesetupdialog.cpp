// MIT License - see LICENSE
#include <QtPrintSupport/qpagesetupdialog.h>
#include <QtPrintSupport/qprinterinfo.h>

#include "qprintdialog_p.h"

#include <QtWidgets/qboxlayout.h>
#include <QtWidgets/qcombobox.h>
#include <QtWidgets/qdialogbuttonbox.h>
#include <QtWidgets/qformlayout.h>
#include <QtWidgets/qgridlayout.h>
#include <QtWidgets/qgroupbox.h>
#include <QtWidgets/qlabel.h>
#include <QtWidgets/qradiobutton.h>
#include <QtWidgets/qspinbox.h>

#include <algorithm>

struct QPageSetupDialog::Data {
    QComboBox *pageSize = nullptr;
    QRadioButton *portrait = nullptr;
    QRadioButton *landscape = nullptr;
    QDoubleSpinBox *left = nullptr;
    QDoubleSpinBox *top = nullptr;
    QDoubleSpinBox *right = nullptr;
    QDoubleSpinBox *bottom = nullptr;
    QList<QPageSize> sizes;
};

/*!
    \class QPageSetupDialog
    \inmodule NtPrintSupport
    \since 6.2
    \brief The QPageSetupDialog class provides a configuration dialog for the page-related options on a printer.

    The dialog lets the user choose the paper size, the orientation and the
    margins, in millimeters. When the user accepts it, they are written to the
    printer's page layout:

    \code
    QPageSetupDialog dialog(&printer, window);
    if (dialog.exec() == QDialog::Accepted)
        relayout(printer.pageLayout());
    \endcode

    \differences
    The dialog is always drawn by Nt and the margins are always in
    millimeters. The texts are not translated.
    \enddifferences

    \sa QPrinter, QPrintDialog
*/

/*!
    Constructs a page setup dialog with the given \a parent that edits the
    page layout of \a printer.
*/
QPageSetupDialog::QPageSetupDialog(QPrinter *printer, QWidget *parent)
    : QDialog(parent), m_d(std::make_unique<Data>()), m_printer(printer) {
    init();
}

/*!
    Constructs a page setup dialog with the given \a parent that edits the
    page layout of a printer of its own, for the default printer.

    \sa printer()
*/
QPageSetupDialog::QPageSetupDialog(QWidget *parent)
    : QDialog(parent), m_d(std::make_unique<Data>()), m_ownPrinter(std::make_unique<QPrinter>()),
      m_printer(m_ownPrinter.get()) {
    init();
}

/*!
    Destroys the dialog.
*/
QPageSetupDialog::~QPageSetupDialog() = default;

void QPageSetupDialog::init() {
    setWindowTitle(QStringLiteral("Page Setup"));
    Data &d = *m_d;
    auto *layout = new QVBoxLayout(this);

    auto *paperGroup = new QGroupBox(QStringLiteral("Paper"));
    auto *paperForm = new QFormLayout(paperGroup);
    d.pageSize = new QComboBox;
    paperForm->addRow(QStringLiteral("Page size:"), d.pageSize);
    layout->addWidget(paperGroup);

    auto *orientationGroup = new QGroupBox(QStringLiteral("Orientation"));
    auto *orientationLayout = new QHBoxLayout(orientationGroup);
    d.portrait = new QRadioButton(QStringLiteral("Portrait"));
    d.landscape = new QRadioButton(QStringLiteral("Landscape"));
    orientationLayout->addWidget(d.portrait);
    orientationLayout->addWidget(d.landscape);
    layout->addWidget(orientationGroup);

    auto *marginsGroup = new QGroupBox(QStringLiteral("Margins (mm)"));
    auto *marginsLayout = new QGridLayout(marginsGroup);
    const auto spin = [] {
        auto *box = new QDoubleSpinBox;
        box->setDecimals(1);
        box->setSingleStep(1.0);
        return box;
    };
    d.top = spin();
    d.left = spin();
    d.right = spin();
    d.bottom = spin();
    marginsLayout->addWidget(new QLabel(QStringLiteral("Top:")), 0, 1);
    marginsLayout->addWidget(d.top, 0, 2);
    marginsLayout->addWidget(new QLabel(QStringLiteral("Left:")), 1, 0);
    marginsLayout->addWidget(d.left, 1, 1);
    marginsLayout->addWidget(new QLabel(QStringLiteral("Right:")), 1, 2);
    marginsLayout->addWidget(d.right, 1, 3);
    marginsLayout->addWidget(new QLabel(QStringLiteral("Bottom:")), 2, 1);
    marginsLayout->addWidget(d.bottom, 2, 2);
    layout->addWidget(marginsGroup);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    layout->addWidget(buttons);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(d.pageSize, &QComboBox::currentIndexChanged, this, [this](int) { updateMargins(); });
    connect(d.landscape, &QAbstractButton::toggled, this, [this](bool) { updateMargins(); });
    readPrinter();
}

// Fills the controls from the printer's page layout.
void QPageSetupDialog::readPrinter() {
    Data &d = *m_d;
    const QPageLayout layout =
        m_printer ? m_printer->pageLayout() : QPageLayout(QPageSize(QPageSize::A4), QPageLayout::Portrait, QMarginsF());
    const QPrinterInfo info = m_printer ? QPrinterInfo(*m_printer) : QPrinterInfo();
    d.sizes = info.supportedPageSizes().isEmpty() ? QtPrivate::commonPageSizes() : info.supportedPageSizes();
    bool known = false;
    for (const QPageSize &size : d.sizes)
        known = known || size.isEquivalentTo(layout.pageSize());
    if (!known && layout.pageSize().isValid())
        d.sizes << layout.pageSize();
    const bool blocked = d.pageSize->blockSignals(true);
    QtPrivate::fillPageSizes(d.pageSize, d.sizes, layout.pageSize());
    d.pageSize->blockSignals(blocked);
    (layout.orientation() == QPageLayout::Landscape ? d.landscape : d.portrait)->setChecked(true);
    updateMargins();
    const QMarginsF margins = layout.margins(QPageLayout::Millimeter);
    d.left->setValue(margins.left());
    d.top->setValue(margins.top());
    d.right->setValue(margins.right());
    d.bottom->setValue(margins.bottom());
}

// Limits the margins to what fits the chosen page.
void QPageSetupDialog::updateMargins() {
    Data &d = *m_d;
    const int index = d.pageSize->currentIndex();
    if (index < 0 || index >= d.sizes.size())
        return;
    QSizeF size = d.sizes.at(index).size(QPageSize::Millimeter);
    if (d.landscape->isChecked())
        size.transpose();
    const double halfWidth = std::max(0.0, size.width() / 2 - 1);
    const double halfHeight = std::max(0.0, size.height() / 2 - 1);
    d.left->setRange(0, halfWidth);
    d.right->setRange(0, halfWidth);
    d.top->setRange(0, halfHeight);
    d.bottom->setRange(0, halfHeight);
}

// Writes the chosen page layout to the printer.
void QPageSetupDialog::writePrinter() {
    if (!m_printer)
        return;
    Data &d = *m_d;
    const int index = d.pageSize->currentIndex();
    const QPageSize size =
        index >= 0 && index < d.sizes.size() ? d.sizes.at(index) : m_printer->pageLayout().pageSize();
    QPageLayout layout(size, d.landscape->isChecked() ? QPageLayout::Landscape : QPageLayout::Portrait,
                       QMarginsF(d.left->value(), d.top->value(), d.right->value(), d.bottom->value()),
                       QPageLayout::Millimeter);
    m_printer->setPageLayout(layout);
}

/*!
    \reimp

    Fills the controls from the printer and shows the dialog modally.
    Returns QDialog::Accepted if the user accepted it.
*/
int QPageSetupDialog::exec() {
    readPrinter();
    return QDialog::exec();
}

/*!
    \reimp

    Closes the dialog with \a result, writing the page layout to the printer
    if it is QDialog::Accepted.
*/
void QPageSetupDialog::done(int result) {
    if (result == Accepted)
        writePrinter();
    QDialog::done(result);
    if (m_receiver) {
        disconnect(this, SIGNAL(accepted()), m_receiver, m_member.constData());
        m_receiver = nullptr;
        m_member.clear();
    }
}

/*!
    \reimp

    Fills the controls from the printer when the dialog is shown with
    \a visible \c true.
*/
void QPageSetupDialog::setVisible(bool visible) {
    if (visible && !isVisible())
        readPrinter();
    QDialog::setVisible(visible);
}

/*!
    \overload

    Shows the dialog modally to its window and returns at once. When the
    user accepts it, the slot \a member of \a receiver is called. The
    connection is removed when the dialog closes.
*/
void QPageSetupDialog::open(QObject *receiver, const char *member) {
    if (receiver && member) {
        connect(this, SIGNAL(accepted()), receiver, member);
        m_receiver = receiver;
        m_member = member;
    }
    QDialog::open();
}

/*!
    Returns the printer whose page layout the dialog edits.
*/
QPrinter *QPageSetupDialog::printer() { return m_printer; }

#include "moc_qpagesetupdialog.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
