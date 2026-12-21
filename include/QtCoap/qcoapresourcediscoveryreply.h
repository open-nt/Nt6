// MIT License - see LICENSE
#pragma once

#include <QtCoap/qcoapreply.h>
#include <QtCoap/qcoapresource.h>
#include <QtCore/qlist.h>

class QCoapResourceDiscoveryReply : public QCoapReply {
    Q_OBJECT

public:
    QList<QCoapResource> resources() const;

Q_SIGNALS:
    /*!
        This signal is emitted with the \a resources that one response to the discovery of \a reply listed. A
        multicast discovery emits it once for each node that answers.
    */
    void discovered(QCoapResourceDiscoveryReply *reply, QList<QCoapResource> resources) {
        emitSignal(&QCoapResourceDiscoveryReply::discovered, reply, resources);
    }

private:
    friend struct QCoapClientPrivate;
    friend class QCoapClient;

    explicit QCoapResourceDiscoveryReply(const QCoapRequest &request, QObject *parent = nullptr);

    QList<QCoapResource> m_resources;
};
