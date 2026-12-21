// MIT License - see LICENSE
#pragma once

#include <QtCore/qbytearray.h>
#include <QtCore/qmap.h>
#include <QtCore/qmetatype.h>
#include <QtCore/qmutex.h>
#include <QtCore/qobjectdefs.h>
#include <QtCore/qsharedpointer.h>
#include <QtCore/qstring.h>
#include <QtNetwork/qhostaddress.h>

class QDebug;
class QZeroConfPrivate;

class QZeroConfServiceData {
    Q_GADGET
    Q_PROPERTY(QString name READ name)
    Q_PROPERTY(QString type READ type)
    Q_PROPERTY(QString domain READ domain)
    Q_PROPERTY(QString host READ host)

public:
    ~QZeroConfServiceData();

    QString name() const;
    QString type() const;
    QString domain() const;
    QString host() const;
    QHostAddress ip() const;
    quint32 interfaceIndex() const;
    quint16 port() const;
    QMap<QByteArray, QByteArray> txt() const;

private:
    friend class QZeroConfPrivate;
    QZeroConfServiceData(const QString &name, const QString &type, const QString &domain, quint32 interfaceIndex);
    Q_DISABLE_COPY(QZeroConfServiceData)

    // What names the service never changes; the rest does while other threads may read it.
    const QString m_name;
    const QString m_type;
    const QString m_domain;
    const quint32 m_interfaceIndex;
    mutable QMutex m_mutex;
    QString m_host;
    QHostAddress m_ip;
    quint16 m_port = 0;
    QMap<QByteArray, QByteArray> m_txt;
};

using QZeroConfService = QSharedPointer<QZeroConfServiceData>;
Q_DECLARE_METATYPE(QZeroConfService)

QDebug operator<<(QDebug debug, const QZeroConfService &service);
