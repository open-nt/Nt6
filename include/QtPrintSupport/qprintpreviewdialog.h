// MIT License - see LICENSE
#pragma once

#include <QtPrintSupport/qprinter.h>
#include <QtWidgets/qdialog.h>

#include <memory>

class QPrintPreviewWidget;

class QPrintPreviewDialog : public QDialog {
    Q_OBJECT
public:
    explicit QPrintPreviewDialog(QWidget *parent = nullptr, Qt::WindowFlags flags = Qt::WindowFlags());
    explicit QPrintPreviewDialog(QPrinter *printer, QWidget *parent = nullptr,
                                 Qt::WindowFlags flags = Qt::WindowFlags());
    ~QPrintPreviewDialog() override;

    using QDialog::open;
    void open(QObject *receiver, const char *member);

    QPrinter *printer();

    void setVisible(bool visible) override;
    void done(int result) override;

signals:
    /*!
        This signal is emitted when the preview needs the document: paint
        it on \a printer, as for printing.
    */
    void paintRequested(QPrinter *printer) { emitSignal(&QPrintPreviewDialog::paintRequested, printer); }

private:
    Q_DISABLE_COPY(QPrintPreviewDialog)
    void init(QPrinter *printer);
    void updateNavigation();
    struct Data;
    std::unique_ptr<Data> m_d;
    std::unique_ptr<QPrinter> m_ownPrinter;
    QObject *m_receiver = nullptr;
    QByteArray m_member;
};
