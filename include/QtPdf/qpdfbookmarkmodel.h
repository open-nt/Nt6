// MIT License - see LICENSE
#pragma once

#include <QtCore/qabstractitemmodel.h>
#include <QtPdf/qtpdfglobal.h>

#include <memory>

class QPdfDocument;

class QPdfBookmarkModel : public QAbstractItemModel {
    Q_OBJECT
    Q_PROPERTY(QPdfDocument *document READ document WRITE setDocument NOTIFY documentChanged)

public:
    enum class Role : int { Title = Qt::UserRole, Level, Page, Location, Zoom, NRoles };
    Q_ENUM(Role)

    explicit QPdfBookmarkModel(QObject *parent);
    ~QPdfBookmarkModel() override;

    QPdfDocument *document() const;
    void setDocument(QPdfDocument *document);

    QVariant data(const QModelIndex &index, int role) const override;
    QModelIndex index(int row, int column, const QModelIndex &parent = QModelIndex()) const override;
    QModelIndex parent(const QModelIndex &index) const override;
    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    int columnCount(const QModelIndex &parent = QModelIndex()) const override;
    QHash<int, QByteArray> roleNames() const override;

signals:
    void documentChanged(QPdfDocument *document);

private:
    void rebuild();
    struct Data;
    std::unique_ptr<Data> d;
};
