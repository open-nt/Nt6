// MIT License - see LICENSE
#include "qgeotilefetcher_p.h"

#include <QtCore/qdir.h>
#include <QtCore/qfile.h>
#include <QtCore/qfileinfo.h>
#include <QtCore/qurl.h>
#include <QtNetwork/qnetworkaccessmanager.h>
#include <QtNetwork/qnetworkreply.h>
#include <QtNetwork/qnetworkrequest.h>

namespace QtLocationPrivate {

TileFetcher::TileFetcher(QObject *owner) : m_owner(owner) {}

TileFetcher::~TileFetcher() { abortAll(); }

void TileFetcher::abortAll() {
    // Taken first: abort() finishes a reply, whose handler would change the map while it is walked.
    std::map<TileKey, QPointer<QNetworkReply>> pending;
    pending.swap(m_pending);
    for (auto &entry : pending) {
        if (entry.second) {
            entry.second->disconnect();
            entry.second->abort();
            entry.second->deleteLater();
        }
    }
}

QString TileFetcher::tileUrl(const QString &urlTemplate, const TileKey &key) {
    QString url = urlTemplate;
    url.replace(QStringLiteral("{z}"), QString::number(key.z));
    url.replace(QStringLiteral("{x}"), QString::number(key.x));
    url.replace(QStringLiteral("{y}"), QString::number(key.y));
    url.replace(QStringLiteral("{s}"), QString(QChar(static_cast<char16_t>(u'a' + (key.x + key.y) % 3))));
    return url;
}

QByteArray TileFetcher::readFromDisk(const TileKey &key) const {
    const QString relative = QStringLiteral("/%1/%2/%3").arg(key.z).arg(key.x).arg(key.y);
    for (const QString &directory : {offlineDirectory, cacheDirectory}) {
        if (directory.isEmpty())
            continue;
        for (const char *extension : {".png", ".jpg", ".jpeg"}) {
            QFile file(directory + relative + QLatin1String(extension));
            if (file.exists() && file.open(QIODevice::ReadOnly)) {
                const QByteArray data = file.readAll();
                if (!data.isEmpty())
                    return data;
            }
        }
    }
    return QByteArray();
}

bool TileFetcher::download(const TileKey &key) {
    if (isPending(key) || hasFailed(key) || !networkEnabled || urlTemplate.isEmpty() || pendingCount() >= maxRequests)
        return false;
    if (!m_manager)
        m_manager = new QNetworkAccessManager(m_owner);
    QNetworkRequest request{QUrl(tileUrl(urlTemplate, key))};
    request.setRawHeader("User-Agent", userAgent.toUtf8());
    QNetworkReply *reply = m_manager->get(request);
    m_pending[key] = reply;
    QObject::connect(reply, &QNetworkReply::finished, m_owner, [this, key, reply] { replyFinished(key, reply); });
    return true;
}

void TileFetcher::replyFinished(const TileKey &key, QNetworkReply *reply) {
    reply->deleteLater();
    m_pending.erase(key);
    const QByteArray data = reply->readAll();
    const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    bool ok = false;
    if (reply->error() == QNetworkReply::NoError && status < 400 && !data.isEmpty())
        ok = arrived ? arrived(key, data) : true;
    if (!ok) {
        m_failed.insert(key);
    } else if (!cacheDirectory.isEmpty()) {
        const QString folder = cacheDirectory + QStringLiteral("/%1/%2").arg(key.z).arg(key.x);
        QDir().mkpath(folder);
        const bool jpeg = data.startsWith("\xff\xd8");
        QFile file(folder + QStringLiteral("/%1").arg(key.y) +
                   (jpeg ? QStringLiteral(".jpg") : QStringLiteral(".png")));
        if (file.open(QIODevice::WriteOnly))
            file.write(data);
    }
    if (finished)
        finished();
}

} // namespace QtLocationPrivate
