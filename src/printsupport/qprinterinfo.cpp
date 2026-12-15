// MIT License - see LICENSE
#include <QtPrintSupport/qprinterinfo.h>

#include "qprintbackend_p.h"

struct QPrinterInfo::Data : QtPrivate::PrinterDescription {};

/*!
    \class QPrinterInfo
    \inmodule NtPrintSupport
    \since 6.2
    \brief The QPrinterInfo class gives access to information about the printers of the system.

    availablePrinters() lists the printers, defaultPrinter() is the one
    documents go to unless the user picks another, and printerInfo() looks a
    printer up by name. Each QPrinterInfo is a snapshot of what the print
    system said when it was made:

    \code
    for (const QPrinterInfo &info : QPrinterInfo::availablePrinters())
        qDebug() << info.printerName() << info.description() << info.isDefault();

    QPrinter printer(QPrinterInfo::printerInfo("Office"));
    \endcode

    On Unix the printers are those of CUPS, read with its \c lpstat and
    \c lpoptions tools. The default printer is the one named by the \c LPDEST
    or \c PRINTER environment variable, as for \c lp, or else the default of
    CUPS.

    \differences
    Each call asks CUPS again; nothing is cached. The page sizes, resolutions,
    duplex and color modes come from the options of the printer's driver, and
    from its type when the driver has none. minimumPhysicalPageSize() and
    maximumPhysicalPageSize() are the smallest and largest supported sizes.
    There are no printers on Windows, macOS, Android or the web yet.
    \enddifferences

    \sa QPrinter, QPrintDialog
*/

/*!
    Constructs a null QPrinterInfo, which describes no printer.
*/
QPrinterInfo::QPrinterInfo() = default;

/*!
    Constructs a copy of \a other.
*/
QPrinterInfo::QPrinterInfo(const QPrinterInfo &other) = default;

/*!
    Constructs the information of the printer that \a printer prints on, or
    a null QPrinterInfo if it prints to a PDF file.
*/
QPrinterInfo::QPrinterInfo(const QPrinter &printer) {
    if (printer.outputFormat() == QPrinter::NativeFormat)
        m_d = printerInfo(printer.printerName()).m_d;
}

QPrinterInfo::QPrinterInfo(std::shared_ptr<const Data> data) : m_d(std::move(data)) {}

/*!
    Destroys the QPrinterInfo.
*/
QPrinterInfo::~QPrinterInfo() = default;

/*!
    Assigns \a other to this QPrinterInfo and returns a reference to it.
*/
QPrinterInfo &QPrinterInfo::operator=(const QPrinterInfo &other) = default;

/*!
    Returns the name of the printer, by which QPrinter::setPrinterName()
    knows it.
*/
QString QPrinterInfo::printerName() const { return m_d ? m_d->name : QString(); }

/*!
    Returns the description of the printer for people, or its name if it has
    none.
*/
QString QPrinterInfo::description() const { return m_d ? m_d->description : QString(); }

/*!
    Returns where the printer is, as its administrator described it.
*/
QString QPrinterInfo::location() const { return m_d ? m_d->location : QString(); }

/*!
    Returns the make and model of the printer.
*/
QString QPrinterInfo::makeAndModel() const { return m_d ? m_d->makeAndModel : QString(); }

/*!
    Returns \c true if this QPrinterInfo describes no printer.
*/
bool QPrinterInfo::isNull() const { return !m_d; }

/*!
    Returns \c true if the printer is the default printer.
*/
bool QPrinterInfo::isDefault() const { return m_d && m_d->isDefault; }

/*!
    Returns \c true if the printer is on the network rather than attached to
    this computer.
*/
bool QPrinterInfo::isRemote() const { return m_d && m_d->remote; }

/*!
    Returns the state of the printer: Idle, Active while it prints, or Error
    if it is stopped.
*/
QPrinter::PrinterState QPrinterInfo::state() const { return m_d ? m_d->state : QPrinter::Idle; }

/*!
    Returns the page sizes the printer prints on.
*/
QList<QPageSize> QPrinterInfo::supportedPageSizes() const { return m_d ? m_d->pageSizes : QList<QPageSize>(); }

/*!
    Returns the page size the printer prints on by default.
*/
QPageSize QPrinterInfo::defaultPageSize() const { return m_d ? m_d->defaultPageSize : QPageSize(); }

/*!
    Returns \c true if the printer takes page sizes of the application's own.
*/
bool QPrinterInfo::supportsCustomPageSizes() const { return m_d && m_d->customPageSizes; }

/*!
    Returns the smallest supported page size, by area.
*/
QPageSize QPrinterInfo::minimumPhysicalPageSize() const {
    QPageSize smallest;
    for (const QPageSize &size : supportedPageSizes()) {
        const QSizeF points = size.size(QPageSize::Point);
        if (!smallest.isValid() || points.width() * points.height() < smallest.size(QPageSize::Point).width() *
                                                                          smallest.size(QPageSize::Point).height())
            smallest = size;
    }
    return smallest;
}

/*!
    Returns the largest supported page size, by area.
*/
QPageSize QPrinterInfo::maximumPhysicalPageSize() const {
    QPageSize largest;
    for (const QPageSize &size : supportedPageSizes()) {
        const QSizeF points = size.size(QPageSize::Point);
        if (!largest.isValid() || points.width() * points.height() >
                                      largest.size(QPageSize::Point).width() * largest.size(QPageSize::Point).height())
            largest = size;
    }
    return largest;
}

/*!
    Returns the resolutions, in dots per inch, the printer offers.
*/
QList<int> QPrinterInfo::supportedResolutions() const { return m_d ? m_d->resolutions : QList<int>(); }

/*!
    Returns the duplex mode the printer uses by default.
*/
QPrinter::DuplexMode QPrinterInfo::defaultDuplexMode() const { return m_d ? m_d->defaultDuplex : QPrinter::DuplexNone; }

/*!
    Returns the duplex modes the printer offers. DuplexAuto is among them
    when it prints on both sides.
*/
QList<QPrinter::DuplexMode> QPrinterInfo::supportedDuplexModes() const {
    return m_d ? m_d->duplexModes : QList<QPrinter::DuplexMode>();
}

/*!
    Returns the color mode the printer uses by default.
*/
QPrinter::ColorMode QPrinterInfo::defaultColorMode() const { return m_d ? m_d->defaultColor : QPrinter::GrayScale; }

/*!
    Returns the color modes the printer offers.
*/
QList<QPrinter::ColorMode> QPrinterInfo::supportedColorModes() const {
    return m_d ? m_d->colorModes : QList<QPrinter::ColorMode>();
}

/*!
    Returns the names of the printers of the system.
*/
QStringList QPrinterInfo::availablePrinterNames() { return QtPrivate::PrintBackend::printerNames(); }

/*!
    Returns the printers of the system.
*/
QList<QPrinterInfo> QPrinterInfo::availablePrinters() {
    QList<QPrinterInfo> printers;
    for (const QString &name : availablePrinterNames()) {
        const QPrinterInfo info = printerInfo(name);
        if (!info.isNull())
            printers << info;
    }
    return printers;
}

/*!
    Returns the name of the default printer, or an empty string if there is
    none.
*/
QString QPrinterInfo::defaultPrinterName() { return QtPrivate::PrintBackend::defaultPrinterName(); }

/*!
    Returns the default printer, or a null QPrinterInfo if there is none.
*/
QPrinterInfo QPrinterInfo::defaultPrinter() { return printerInfo(defaultPrinterName()); }

/*!
    Returns the printer called \a printerName, or a null QPrinterInfo if the
    system has none of that name.
*/
QPrinterInfo QPrinterInfo::printerInfo(const QString &printerName) {
    auto data = std::make_shared<Data>();
    if (!QtPrivate::PrintBackend::describe(printerName, data.get()))
        return QPrinterInfo();
    return QPrinterInfo(std::shared_ptr<const Data>(std::move(data)));
}
