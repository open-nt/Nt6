// MIT License - see LICENSE
#pragma once

#include <QtCore/qstring.h>
#include <QtWidgets/qwidget.h>

#include <memory>

class QPdfDocument;

class QPdfPageSelector : public QWidget {
    Q_OBJECT
    Q_PROPERTY(QPdfDocument *document READ document WRITE setDocument NOTIFY documentChanged)
    Q_PROPERTY(int currentPage READ currentPage WRITE setCurrentPage NOTIFY currentPageChanged)
    Q_PROPERTY(QString currentPageLabel READ currentPageLabel NOTIFY currentPageLabelChanged)

public:
    QPdfPageSelector() : QPdfPageSelector(nullptr) {}
    explicit QPdfPageSelector(QWidget *parent);
    ~QPdfPageSelector() override;

    void setDocument(QPdfDocument *document);
    QPdfDocument *document() const;

    int currentPage() const;
    QString currentPageLabel() const;

public slots:
    void setCurrentPage(int index);

signals:
    void documentChanged(QPdfDocument *document);
    void currentPageChanged(int index);
    void currentPageLabelChanged(const QString &label);

private:
    void documentStatusChanged();
    struct Data;
    std::unique_ptr<Data> d;
};
