// MIT License - see LICENSE
#pragma once

#include <QtCore/qbytearray.h>
#include <QtCore/qpointer.h>
#include <QtNetwork/qnetworkaccessmanager.h>
#include <QtNetwork/qnetworkreply.h>
#include <QtNetwork/qnetworkrequest.h>
#include <QtTaskTree/qtasktree.h>

namespace QtTaskTree {

/*!
    \class QtTaskTree::QNetworkReplyWrapper
    \inmodule NtTaskTree
    \brief The QNetworkReplyWrapper class sends a network request as a task.

    Set the manager and the request in the setup handler of a QNetworkReplyWrapperTask, and read reply() in its done
    handler:

    \code
    const auto onSetup = [this](QNetworkReplyWrapper &wrapper) {
        wrapper.setNetworkAccessManager(&m_manager);
        wrapper.setRequest(QNetworkRequest(QUrl("https://example.com/")));
    };
    const auto onDone = [](const QNetworkReplyWrapper &wrapper, DoneWith result) {
        if (result == DoneWith::Success)
            qDebug() << wrapper.reply()->readAll();
    };
    const Group recipe { QNetworkReplyWrapperTask(onSetup, onDone) };
    \endcode

    The task succeeds if QNetworkReply::error() is QNetworkReply::NoError, so an HTTP status such as 404 is an error.

    \differences
    None are known.
    \enddifferences

    \since 6.11
*/
class QNetworkReplyWrapper final : public QObject {
    Q_OBJECT
public:
    explicit QNetworkReplyWrapper(QObject *parent = nullptr);
    ~QNetworkReplyWrapper() override;

    void setNetworkAccessManager(QNetworkAccessManager *manager);
    void setRequest(const QNetworkRequest &request);
    void setOperation(QNetworkAccessManager::Operation operation);
    void setVerb(const QByteArray &verb);
    void setData(const QByteArray &data);

    void start();
    QNetworkReply *reply() const;

signals:
    /*!
        This signal is emitted when the request was sent and reply() is there.
    */
    void started() { emitSignal(&QNetworkReplyWrapper::started); }
    /*!
        This signal is emitted as the reply receives data: \a bytesReceived of \a bytesTotal, or of -1 if the total is
        not known.
    */
    void downloadProgress(qint64 bytesReceived, qint64 bytesTotal) {
        emitSignal(&QNetworkReplyWrapper::downloadProgress, bytesReceived, bytesTotal);
    }
#ifndef QT_NO_SSL
    /*!
        This signal is emitted when the TLS connection of the reply has \a errors. Call
        QNetworkReply::ignoreSslErrors() of reply() in a slot to go on.
    */
    void sslErrors(const QList<QSslError> &errors) { emitSignal(&QNetworkReplyWrapper::sslErrors, errors); }
#endif
    /*!
        This signal is emitted when the reply has finished with \a result. The reply is destroyed after it.
    */
    void done(QtTaskTree::DoneResult result) { emitSignal(&QNetworkReplyWrapper::done, result); }

private:
    QPointer<QNetworkAccessManager> m_manager;
    QNetworkRequest m_request;
    QNetworkAccessManager::Operation m_operation = QNetworkAccessManager::GetOperation;
    QByteArray m_verb;
    QByteArray m_data;
    QPointer<QNetworkReply> m_reply;
};

/*!
    A task that sends a network request.
*/
using QNetworkReplyWrapperTask = QCustomTask<QNetworkReplyWrapper>;

} // namespace QtTaskTree
