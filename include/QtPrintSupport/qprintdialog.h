// MIT License - see LICENSE
#pragma once

#include <QtPrintSupport/qabstractprintdialog.h>

#include <memory>

class QPrintDialog : public QAbstractPrintDialog {
    Q_OBJECT
public:
    explicit QPrintDialog(QPrinter *printer, QWidget *parent = nullptr);
    explicit QPrintDialog(QWidget *parent = nullptr);
    ~QPrintDialog() override;

    int exec() override;
    void accept() override;
    void done(int result) override;
    void setVisible(bool visible) override;

    using QDialog::open;
    void open(QObject *receiver, const char *member);

signals:
    /*!
        This signal is emitted when the user accepts the dialog, with the
        \a printer that its settings were written to.
    */
    void accepted(QPrinter *printer) { emitSignal(&QPrintDialog::accepted, printer); }

protected:
    void optionsChanged() override;

private:
    Q_DISABLE_COPY(QPrintDialog)
    void init();
    void readPrinter();
    void writePrinter();
    void updateControls();
    struct Data;
    std::unique_ptr<Data> m_d;
    std::unique_ptr<QPrinter> m_ownPrinter;
    QObject *m_receiver = nullptr;
    QByteArray m_member;
};
