// MIT License - see LICENSE
#pragma once

#include <QtCoap/qcoapglobal.h>
#include <QtCoap/qcoapmessage.h>
#include <QtCoap/qcoapnamespace.h>
#include <QtCoap/qcoaprequest.h>
#include <QtCore/qiodevice.h>
#include <QtCore/qurl.h>

struct QCoapClientPrivate;

class QCoapReply : public QIODevice {
    Q_OBJECT

public:
    ~QCoapReply() override;

    QtCoap::ResponseCode responseCode() const;
    QCoapMessage message() const;
    QCoapRequest request() const;
    QUrl url() const;
    QtCoap::Method method() const;
    QtCoap::Error errorReceived() const;
    bool isRunning() const;
    bool isFinished() const;
    bool isAborted() const;
    bool isSuccessful() const;
    void abortRequest();

    bool isSequential() const override;
    qint64 bytesAvailable() const override;

Q_SIGNALS:
    /*!
        This signal is emitted once the exchange of \a reply ends: with a response, an error or an abort. For an
        observation it is emitted once, when the observation ends.

        \sa QCoapClient::finished()
    */
    void finished(QCoapReply *reply) { emitSignal(&QCoapReply::finished, reply); }
    /*!
        This signal is emitted for each notification \a message that \a reply receives from an observed resource,
        the first response included.

        \sa QCoapClient::observe()
    */
    void notified(QCoapReply *reply, const QCoapMessage &message) { emitSignal(&QCoapReply::notified, reply, message); }
    /*!
        This signal is emitted when the exchange of \a reply fails with \a error, before finished().
    */
    void error(QCoapReply *reply, QtCoap::Error error) { emitSignal(&QCoapReply::error, reply, error); }
    /*!
        This signal is emitted when a running exchange is aborted, by abortRequest() or by deleting the reply.
        \a token is the token of the exchange.
    */
    void aborted(const QCoapToken &token) { emitSignal(&QCoapReply::aborted, token); }

protected:
    explicit QCoapReply(const QCoapRequest &request, QObject *parent = nullptr);
    qint64 readData(char *data, qint64 maxSize) override;
    qint64 writeData(const char *data, qint64 maxSize) override;

private:
    friend struct QCoapClientPrivate;
    friend class QCoapClient;

    QCoapRequest m_request;
    QCoapMessage m_message;
    QtCoap::ResponseCode m_responseCode = QtCoap::EmptyMessage;
    QtCoap::Error m_error = QtCoap::Error::Ok;
    bool m_running = false;
    bool m_finished = false;
    bool m_aborted = false;
    QByteArray m_buffer;
    qint64 m_bufferPos = 0;
    QCoapClientPrivate *m_client = nullptr;
};
