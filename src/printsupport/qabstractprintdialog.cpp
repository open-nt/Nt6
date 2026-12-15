// MIT License - see LICENSE
#include <QtPrintSupport/qabstractprintdialog.h>

#include <QtCore/qdebug.h>

/*!
    \class QAbstractPrintDialog
    \inmodule NtPrintSupport
    \since 6.2
    \brief The QAbstractPrintDialog class provides a base implementation for print dialogs used to configure printers.

    It holds what QPrintDialog shows: the printer whose settings it edits,
    the options that say which controls appear, and the range of pages the
    user may choose from. The page range and print range are read from and
    written to the printer. Use QPrintDialog; this class is not meant to be
    shown on its own.

    \differences
    setOptionTabs() adds the widgets as tabs next to the general settings of
    QPrintDialog. Nt's dialog is never native.
    \enddifferences

    \sa QPrintDialog, QPrinter
*/

/*!
    \enum QAbstractPrintDialog::PrintRange

    This enum says which pages the user chose; it has the values of
    QPrinter::PrintRange.

    \value AllPages All pages.
    \value Selection The selection.
    \value PageRange The pages from fromPage() to toPage().
    \value CurrentPage The current page.
*/

/*!
    \enum QAbstractPrintDialog::PrintDialogOption

    These options say which controls the dialog offers.
    PrintDialogOptions is a typedef for \c{QFlags<PrintDialogOption>}.

    \value PrintToFile Offer to print to a PDF file.
    \value PrintSelection Offer to print the selection.
    \value PrintPageRange Offer to print a range of pages.
    \value PrintShowPageSize Show the page size and orientation.
    \value PrintCollateCopies Offer to collate copies.
    \value PrintCurrentPage Offer to print the current page.
*/

/*!
    Constructs a dialog with the given \a parent that edits the settings of
    \a printer. The options are PrintToFile, PrintPageRange,
    PrintShowPageSize and PrintCollateCopies.
*/
QAbstractPrintDialog::QAbstractPrintDialog(QPrinter *printer, QWidget *parent)
    : QDialog(parent), m_printer(printer),
      m_options(PrintToFile | PrintPageRange | PrintShowPageSize | PrintCollateCopies) {
    if (!printer)
        qWarning("QAbstractPrintDialog: the printer must not be null");
}

/*!
    Destroys the dialog.
*/
QAbstractPrintDialog::~QAbstractPrintDialog() = default;

/*!
    Sets the widgets that the dialog shows as tabs next to its own settings
    to \a tabs. The dialog takes them over.
*/
void QAbstractPrintDialog::setOptionTabs(const QList<QWidget *> &tabs) {
    m_tabs = tabs;
    optionsChanged();
}

/*!
    Sets the print range of the printer to \a range.
*/
void QAbstractPrintDialog::setPrintRange(QAbstractPrintDialog::PrintRange range) {
    if (m_printer)
        m_printer->setPrintRange(static_cast<QPrinter::PrintRange>(range));
}

/*!
    Returns the print range of the printer.
*/
QAbstractPrintDialog::PrintRange QAbstractPrintDialog::printRange() const {
    return m_printer ? static_cast<PrintRange>(m_printer->printRange()) : AllPages;
}

/*!
    Sets the pages the user may choose from to \a min through \a max.
*/
void QAbstractPrintDialog::setMinMax(int min, int max) {
    if (min > max) {
        qWarning("QAbstractPrintDialog::setMinMax(): min must not be greater than max");
        return;
    }
    m_minPage = min;
    m_maxPage = max;
    optionsChanged();
}

/*!
    Returns the first page the user may choose. The default is 1.
*/
int QAbstractPrintDialog::minPage() const { return m_minPage; }

/*!
    Returns the last page the user may choose. The default is 9999.
*/
int QAbstractPrintDialog::maxPage() const { return m_maxPage; }

/*!
    Sets the page range of the printer to \a fromPage through \a toPage,
    widening the pages the user may choose from if they lie outside them.
*/
void QAbstractPrintDialog::setFromTo(int fromPage, int toPage) {
    if (fromPage > toPage) {
        qWarning("QAbstractPrintDialog::setFromTo(): fromPage must not be greater than toPage");
        return;
    }
    if (fromPage > 0 && fromPage < m_minPage)
        m_minPage = fromPage;
    if (toPage > m_maxPage)
        m_maxPage = toPage;
    if (m_printer)
        m_printer->setFromTo(fromPage, toPage);
    optionsChanged();
}

/*!
    Returns the first page of the printer's page range, or 0 if none is set.
*/
int QAbstractPrintDialog::fromPage() const { return m_printer ? m_printer->fromPage() : 0; }

/*!
    Returns the last page of the printer's page range, or 0 if none is set.
*/
int QAbstractPrintDialog::toPage() const { return m_printer ? m_printer->toPage() : 0; }

/*!
    Turns \a option on if \a on is \c true, and off otherwise.
*/
void QAbstractPrintDialog::setOption(QAbstractPrintDialog::PrintDialogOption option, bool on) {
    PrintDialogOptions options = m_options;
    if (on)
        options |= option;
    else
        options &= ~PrintDialogOptions(option);
    setOptions(options);
}

/*!
    Returns \c true if \a option is on.
*/
bool QAbstractPrintDialog::testOption(QAbstractPrintDialog::PrintDialogOption option) const {
    return m_options.testFlag(option);
}

/*!
    Sets the options of the dialog to \a options.
*/
void QAbstractPrintDialog::setOptions(QAbstractPrintDialog::PrintDialogOptions options) {
    m_options = options;
    optionsChanged();
}

/*!
    Returns the options of the dialog.
*/
QAbstractPrintDialog::PrintDialogOptions QAbstractPrintDialog::options() const { return m_options; }

/*!
    Returns the printer whose settings the dialog edits.
*/
QPrinter *QAbstractPrintDialog::printer() const { return m_printer; }

/*!
    \fn QList<QWidget *> QAbstractPrintDialog::optionTabs() const
    \internal
*/

/*!
    \fn void QAbstractPrintDialog::optionsChanged()
    \internal
*/

#include "moc_qabstractprintdialog.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
