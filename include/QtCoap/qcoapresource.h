// MIT License - see LICENSE
#pragma once

#include <QtCore/qmetatype.h>
#include <QtCore/qstring.h>
#include <QtNetwork/qhostaddress.h>

class QCoapResource {
public:
    QCoapResource();
    QCoapResource(const QCoapResource &other);
    QCoapResource(QCoapResource &&other) noexcept;
    QCoapResource &operator=(const QCoapResource &other);
    QCoapResource &operator=(QCoapResource &&other) noexcept;
    ~QCoapResource();

    void swap(QCoapResource &other) noexcept;

    QHostAddress host() const;
    QString path() const;
    QString title() const;
    bool observable() const;
    QString resourceType() const;
    QString interface() const;
    int maximumSize() const;
    uint contentFormat() const;

    void setHost(const QHostAddress &host);
    void setPath(const QString &path);
    void setTitle(const QString &title);
    void setObservable(bool observable);
    void setResourceType(const QString &resourceType);
    void setInterface(const QString &interface);
    void setMaximumSize(int maximumSize);
    void setContentFormat(uint contentFormat);

private:
    QHostAddress m_host;
    QString m_path;
    QString m_title;
    bool m_observable = false;
    QString m_resourceType;
    QString m_interface;
    int m_maximumSize = -1;
    uint m_contentFormat = 0;
};

Q_DECLARE_METATYPE(QCoapResource)
