// MIT License - see LICENSE
#pragma once

#include <QtCore/qflags.h>
#include <QtCore/qlist.h>
#include <QtPrintSupport/qprinter.h>
#include <QtWidgets/qdialog.h>

class QAbstractPrintDialog : public QDialog {
    Q_OBJECT
public:
    enum PrintRange { AllPages, Selection, PageRange, CurrentPage };
    Q_ENUM(PrintRange)

    enum PrintDialogOption {
        PrintToFile = 0x0001,
        PrintSelection = 0x0002,
        PrintPageRange = 0x0004,
        PrintShowPageSize = 0x0008,
        PrintCollateCopies = 0x0010,
        PrintCurrentPage = 0x0040
    };
    Q_ENUM(PrintDialogOption)
    Q_DECLARE_FLAGS(PrintDialogOptions, PrintDialogOption)

    explicit QAbstractPrintDialog(QPrinter *printer, QWidget *parent = nullptr);
    ~QAbstractPrintDialog() override;

    void setOptionTabs(const QList<QWidget *> &tabs);

    void setPrintRange(QAbstractPrintDialog::PrintRange range);
    QAbstractPrintDialog::PrintRange printRange() const;

    void setMinMax(int min, int max);
    int minPage() const;
    int maxPage() const;

    void setFromTo(int fromPage, int toPage);
    int fromPage() const;
    int toPage() const;

    void setOption(QAbstractPrintDialog::PrintDialogOption option, bool on = true);
    bool testOption(QAbstractPrintDialog::PrintDialogOption option) const;
    void setOptions(QAbstractPrintDialog::PrintDialogOptions options);
    QAbstractPrintDialog::PrintDialogOptions options() const;

    QPrinter *printer() const;

protected:
    // The tabs given to setOptionTabs(), for QPrintDialog to show.
    QList<QWidget *> optionTabs() const { return m_tabs; }
    // Called when the options change, for the dialog to show or hide its controls.
    virtual void optionsChanged() {}

private:
    Q_DISABLE_COPY(QAbstractPrintDialog)
    QPrinter *m_printer;
    QList<QWidget *> m_tabs;
    PrintDialogOptions m_options;
    int m_minPage = 1;
    int m_maxPage = 9999;
};

Q_DECLARE_OPERATORS_FOR_FLAGS(QAbstractPrintDialog::PrintDialogOptions)
