// MIT License - see LICENSE
#pragma once

#include <QtCore/qabstractitemmodel.h>
#include <QtCore/qlist.h>
#include <QtPdf/qpdflink.h>
#include <QtPdf/qtpdfglobal.h>

#include <memory>

class QPdfDocument;

class QPdfSearchModel : public QAbstractListModel {
    Q_OBJECT
    Q_PROPERTY(QPdfDocument *document READ document WRITE setDocument NOTIFY documentChanged)
    Q_PROPERTY(QString searchString READ searchString WRITE setSearchString NOTIFY searchStringChanged)
    Q_PROPERTY(int count READ count NOTIFY countChanged FINAL)
    Q_PROPERTY(Status status READ status NOTIFY statusChanged FINAL)

public:
    enum class Role : int { Page = Qt::UserRole, IndexOnPage, Location, ContextBefore, ContextAfter, NRoles };
    Q_ENUM(Role)

    enum class Status { Null, Searching, Finished };
    Q_ENUM(Status)

    explicit QPdfSearchModel(QObject *parent = nullptr);
    ~QPdfSearchModel() override;

    QList<QPdfLink> resultsOnPage(int page) const;
    QPdfLink resultAtIndex(int index) const;

    QPdfDocument *document() const;
    QString searchString() const;
    int count() const;
    Status status() const;

    QHash<int, QByteArray> roleNames() const override;
    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role) const override;

public slots:
    void setSearchString(const QString &searchString);
    void setDocument(QPdfDocument *document);

signals:
    void documentChanged();
    void searchStringChanged();
    void countChanged();
    void statusChanged(QPdfSearchModel::Status status);

private:
    void update();
    struct Data;
    std::unique_ptr<Data> d;
};
