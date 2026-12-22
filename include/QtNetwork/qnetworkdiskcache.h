// MIT License - see LICENSE
#pragma once

#include <QtCore/qhash.h>
#include <QtCore/qstring.h>
#include <QtNetwork/qabstractnetworkcache.h>

class QBuffer;

class QNetworkDiskCache : public QAbstractNetworkCache {
    Q_OBJECT
public:
    explicit QNetworkDiskCache(QObject *parent = nullptr);
    ~QNetworkDiskCache() override;

    QString cacheDirectory() const;
    void setCacheDirectory(const QString &cacheDir);
    qint64 maximumCacheSize() const;
    void setMaximumCacheSize(qint64 size);

    qint64 cacheSize() const override;
    QNetworkCacheMetaData metaData(const QUrl &url) override;
    void updateMetaData(const QNetworkCacheMetaData &metaData) override;
    QIODevice *data(const QUrl &url) override;
    bool remove(const QUrl &url) override;
    QIODevice *prepare(const QNetworkCacheMetaData &metaData) override;
    void insert(QIODevice *device) override;

    QNetworkCacheMetaData fileMetaData(const QString &fileName) const;

public slots:
    void clear() override;

protected:
    virtual qint64 expire();

private:
    QString fileNameFor(const QUrl &url) const;
    bool writeEntry(const QString &fileName, const QNetworkCacheMetaData &metaData, const QByteArray &body);
    bool readEntry(const QString &fileName, QNetworkCacheMetaData *metaData, QByteArray *body) const;

    QString m_directory;
    qint64 m_maximum = 50 * 1024 * 1024;
    qint64 m_size = 0;
    QHash<QBuffer *, QNetworkCacheMetaData> m_pending;
};
