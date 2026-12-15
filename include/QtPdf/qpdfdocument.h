// MIT License - see LICENSE
#pragma once

#include <QtCore/qobject.h>
#include <QtCore/qsize.h>
#include <QtCore/qstring.h>
#include <QtCore/qstringview.h>
#include <QtGui/qcolor.h>
#include <QtCore/qvariant.h>
#include <QtGui/qimage.h>
#include <QtPdf/qpdfdocumentrenderoptions.h>
#include <QtPdf/qpdfselection.h>
#include <QtPdf/qtpdfglobal.h>

#include <memory>

class QAbstractListModel;
class QIODevice;
class QNetworkReply;

class QPdfDocument : public QObject {
    Q_OBJECT
    Q_PROPERTY(int pageCount READ pageCount NOTIFY pageCountChanged FINAL)
    Q_PROPERTY(QString password READ password WRITE setPassword NOTIFY passwordChanged FINAL)
    Q_PROPERTY(Status status READ status NOTIFY statusChanged FINAL)
    Q_PROPERTY(QAbstractListModel *pageModel READ pageModel NOTIFY pageModelChanged FINAL)

public:
    enum class Status { Null, Loading, Ready, Unloading, Error };
    Q_ENUM(Status)

    enum class Error {
        None,
        Unknown,
        DataNotYetAvailable,
        FileNotFound,
        InvalidFileFormat,
        IncorrectPassword,
        UnsupportedSecurityScheme
    };
    Q_ENUM(Error)

    enum class MetaDataField { Title, Subject, Author, Keywords, Producer, Creator, CreationDate, ModificationDate };
    Q_ENUM(MetaDataField)

    enum class PageModelRole { Label = Qt::UserRole, PointSize, NRoles };
    Q_ENUM(PageModelRole)

    QPdfDocument() : QPdfDocument(nullptr) {}
    explicit QPdfDocument(QObject *parent);
    ~QPdfDocument() override;

    Error load(const QString &fileName);
    Status status() const;
    void load(QIODevice *device);
    void setPassword(const QString &password);
    QString password() const;

    QVariant metaData(MetaDataField field) const;
    Error error() const;
    void close();

    int pageCount() const;
    Q_INVOKABLE QSizeF pagePointSize(int page) const;
    Q_INVOKABLE QString pageLabel(int page);
    Q_INVOKABLE int pageIndexForLabel(const QString &label);
    QAbstractListModel *pageModel();

    QImage render(int page, QSize imageSize, QPdfDocumentRenderOptions options = QPdfDocumentRenderOptions(),
                  QImage::Format format = QImage::Format_ARGB32, QColor fillColor = Qt::transparent);

    Q_INVOKABLE QPdfSelection getSelection(int page, QPointF start, QPointF end);
    Q_INVOKABLE QPdfSelection getSelectionAtIndex(int page, int startIndex, int maxLength);
    Q_INVOKABLE QPdfSelection getAllText(int page);

signals:
    void passwordChanged();
    void passwordRequired();
    void statusChanged(QPdfDocument::Status status);
    void pageCountChanged(int pageCount);
    void pageModelChanged();

private:
    struct Data;
    std::unique_ptr<Data> d;
    void setStatus(Status status);
    void finishLoading(const QByteArray &data);
    friend struct QtPdfPrivate::Access;
};
