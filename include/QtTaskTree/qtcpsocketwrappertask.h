// MIT License - see LICENSE
#pragma once

#include <QtCore/qbytearray.h>
#include <QtNetwork/qhostaddress.h>
#include <QtNetwork/qtcpsocket.h>
#include <QtTaskTree/qtasktree.h>

namespace QtTaskTree {

/*!
    \class QtTaskTree::QTcpSocketWrapper
    \inmodule NtTaskTree
    \brief The QTcpSocketWrapper class is a TCP connection as a task.

    start() connects to the address and port, writes the data that was set, and emits started(). The task finishes when
    the connection ends: with success when it was closed, by either side, and with an error when it could not be made or
    broke.

    \code
    const auto onSetup = [](QTcpSocketWrapper &wrapper) {
        wrapper.setAddress(QHostAddress::LocalHost);
        wrapper.setPort(7);
        wrapper.setData("hello");
    };
    const auto onDone = [](const QTcpSocketWrapper &wrapper) { qDebug() << wrapper.socket()->readAll(); };
    const Group recipe { QTcpSocketWrapperTask(onSetup, onDone) };
    \endcode

    \differences
    Qt does not document which ends of a connection are an error.
    \enddifferences

    \since 6.11
*/
class QTcpSocketWrapper final : public QObject {
    Q_OBJECT
public:
    explicit QTcpSocketWrapper(QObject *parent = nullptr);
    ~QTcpSocketWrapper() override;

    void setAddress(const QHostAddress &address);
    void setPort(quint16 port);
    void setData(const QByteArray &data);

    void start();
    QTcpSocket *socket() const;

signals:
    /*!
        This signal is emitted when the socket is connected and the data has been given to it.
    */
    void started() { emitSignal(&QTcpSocketWrapper::started); }
    /*!
        This signal is emitted when the connection has ended with \a result. The socket is destroyed after it.
    */
    void done(QtTaskTree::DoneResult result) { emitSignal(&QTcpSocketWrapper::done, result); }

private:
    void finish(QtTaskTree::DoneResult result);

    QHostAddress m_address;
    quint16 m_port = 0;
    QByteArray m_data;
    std::unique_ptr<QTcpSocket> m_socket;
};

/*!
    A task that runs a TCP connection.
*/
using QTcpSocketWrapperTask = QCustomTask<QTcpSocketWrapper>;

} // namespace QtTaskTree
