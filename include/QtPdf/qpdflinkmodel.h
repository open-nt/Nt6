// MIT License - see LICENSE
#pragma once

#include <QtCore/qabstractitemmodel.h>
#include <QtCore/qpoint.h>
#include <QtPdf/qpdflink.h>
#include <QtPdf/qtpdfglobal.h>

#include <memory>

class QPdfDocument;

class QPdfLinkModel : public QAbstractListModel {
    Q_OBJECT
    Q_PROPERTY(QPdfDocument *document READ document WRITE setDocument NOTIFY documentChanged)
    Q_PROPERTY(int page READ page WRITE setPage NOTIFY pageChanged)

public:
    enum class Role : int { Link = Qt::UserRole, Rectangle, Url, Page, Location, Zoom, NRoles };
    Q_ENUM(Role)

    explicit QPdfLinkModel(QObject *parent = nullptr);
    ~QPdfLinkModel() override;

    QPdfDocument *document() const;
    int page() const;
    QPdfLink linkAt(QPointF point) const;

    QHash<int, QByteArray> roleNames() const override;
    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role) const override;

public slots:
    void setDocument(QPdfDocument *document);
    void setPage(int page);

signals:
    void documentChanged();
    void pageChanged(int page);

private:
    void update();
    struct Data;
    std::unique_ptr<Data> d;
};
