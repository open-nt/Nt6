// MIT License - see LICENSE
#pragma once

#include <QtPrintSupport/qprinter.h>
#include <QtWidgets/qdialog.h>

#include <memory>

class QPageSetupDialog : public QDialog {
    Q_OBJECT
public:
    explicit QPageSetupDialog(QPrinter *printer, QWidget *parent = nullptr);
    explicit QPageSetupDialog(QWidget *parent = nullptr);
    ~QPageSetupDialog() override;

    int exec() override;
    void done(int result) override;
    void setVisible(bool visible) override;

    using QDialog::open;
    void open(QObject *receiver, const char *member);

    QPrinter *printer();

private:
    Q_DISABLE_COPY(QPageSetupDialog)
    void init();
    void readPrinter();
    void writePrinter();
    void updateMargins();
    struct Data;
    std::unique_ptr<Data> m_d;
    std::unique_ptr<QPrinter> m_ownPrinter;
    QPrinter *m_printer = nullptr;
    QObject *m_receiver = nullptr;
    QByteArray m_member;
};
