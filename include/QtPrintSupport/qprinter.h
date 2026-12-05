// MIT License - see LICENSE
#pragma once

#include <QtCore/qlist.h>
#include <QtCore/qrect.h>
#include <QtCore/qstring.h>
#include <QtGui/qpagedpaintdevice.h>
#include <QtPrintSupport/qtprintsupportglobal.h>

#include <memory>

class QPrinterInfo;

namespace QtPrivate {
struct PrinterAccess;
}

class QPrinter : public QPagedPaintDevice {
public:
    enum PrinterMode { ScreenResolution, PrinterResolution, HighResolution };
    enum PageOrder { FirstPageFirst, LastPageFirst };
    enum ColorMode { GrayScale, Color };
    enum PaperSource {
        OnlyOne,
        Lower,
        Middle,
        Manual,
        Envelope,
        EnvelopeManual,
        Auto,
        Tractor,
        SmallFormat,
        LargeFormat,
        LargeCapacity,
        Cassette,
        FormSource,
        MaxPageSource,
        CustomSource,
        LastPaperSource = CustomSource,
        Upper = OnlyOne
    };
    enum PrinterState { Idle, Active, Aborted, Error };
    enum OutputFormat { NativeFormat, PdfFormat };
    enum PrintRange { AllPages, Selection, PageRange, CurrentPage };
    enum Unit { Millimeter, Point, Inch, Pica, Didot, Cicero, DevicePixel };
    enum DuplexMode { DuplexNone = 0, DuplexAuto, DuplexLongSide, DuplexShortSide };

    explicit QPrinter(QPrinter::PrinterMode mode = ScreenResolution);
    explicit QPrinter(const QPrinterInfo &printer, QPrinter::PrinterMode mode = ScreenResolution);
    ~QPrinter() override;

    void setOutputFormat(QPrinter::OutputFormat format);
    QPrinter::OutputFormat outputFormat() const;

    void setPdfVersion(QPagedPaintDevice::PdfVersion version);
    QPagedPaintDevice::PdfVersion pdfVersion() const;

    void setPrinterName(const QString &name);
    QString printerName() const;
    bool isValid() const;

    void setOutputFileName(const QString &fileName);
    QString outputFileName() const;

    void setPrintProgram(const QString &printProgram);
    QString printProgram() const;

    void setDocName(const QString &name);
    QString docName() const;

    void setCreator(const QString &creator);
    QString creator() const;

    void setPageOrder(QPrinter::PageOrder pageOrder);
    QPrinter::PageOrder pageOrder() const;

    void setResolution(int dpi);
    int resolution() const;

    void setColorMode(QPrinter::ColorMode colorMode);
    QPrinter::ColorMode colorMode() const;

    void setCollateCopies(bool collate);
    bool collateCopies() const;

    void setFullPage(bool fullPage);
    bool fullPage() const;

    void setCopyCount(int count);
    int copyCount() const;
    bool supportsMultipleCopies() const;

    void setPaperSource(QPrinter::PaperSource source);
    QPrinter::PaperSource paperSource() const;

    void setDuplex(QPrinter::DuplexMode duplex);
    QPrinter::DuplexMode duplex() const;

    QList<int> supportedResolutions() const;

    void setFontEmbeddingEnabled(bool enable);
    bool fontEmbeddingEnabled() const;

    QRectF paperRect(QPrinter::Unit unit) const;
    QRectF pageRect(QPrinter::Unit unit) const;

    QString printerSelectionOption() const;
    void setPrinterSelectionOption(const QString &option);

    bool newPage() override;
    bool abort();
    QPrinter::PrinterState printerState() const;

    bool setPageLayout(const QPageLayout &pageLayout) override;

    void setFromTo(int fromPage, int toPage);
    int fromPage() const;
    int toPage() const;

    void setPrintRange(QPrinter::PrintRange range);
    QPrinter::PrintRange printRange() const;

    QPaintEngine *paintEngine() const override;

protected:
    int metric(PaintDeviceMetric id) const override;

private:
    Q_DISABLE_COPY(QPrinter)
    friend struct QtPrivate::PrinterAccess;
    void init(const QPrinterInfo &printer, QPrinter::PrinterMode mode);
    struct Data;
    std::unique_ptr<Data> m_d;
};
