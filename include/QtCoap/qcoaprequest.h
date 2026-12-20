// MIT License - see LICENSE
#pragma once

#include <QtCoap/qcoapmessage.h>
#include <QtCoap/qcoapnamespace.h>
#include <QtCore/qurl.h>

class QCoapRequest : public QCoapMessage {
public:
    explicit QCoapRequest(const QUrl &url = QUrl(), Type type = Type::NonConfirmable, const QUrl &proxyUrl = QUrl());
    explicit QCoapRequest(const char *url, Type type = Type::NonConfirmable);
    QCoapRequest(const QCoapRequest &other);
    QCoapRequest(QCoapRequest &&other) noexcept;
    QCoapRequest &operator=(const QCoapRequest &other);
    QCoapRequest &operator=(QCoapRequest &&other) noexcept;
    ~QCoapRequest();

    void swap(QCoapRequest &other) noexcept;

    QUrl url() const;
    QUrl proxyUrl() const;
    QtCoap::Method method() const;
    bool isObserve() const;
    void setUrl(const QUrl &url);
    void setProxyUrl(const QUrl &proxyUrl);
    void enableObservation();

private:
    friend class QCoapClient;
    friend struct QCoapClientPrivate;

    QUrl m_url;
    QUrl m_proxyUrl;
    QtCoap::Method m_method = QtCoap::Method::Invalid;
};
