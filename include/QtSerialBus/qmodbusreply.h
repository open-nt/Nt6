// MIT License - see LICENSE
#pragma once

#include <QtCore/qlist.h>
#include <QtCore/qobject.h>
#include <QtSerialBus/qmodbusdataunit.h>
#include <QtSerialBus/qmodbusdevice.h>
#include <QtSerialBus/qmodbuspdu.h>

#include <memory>

class QModbusReplyPrivate;

class QModbusReply : public QObject {
    Q_OBJECT
public:
    enum ReplyType { Raw, Common, Broadcast };
    Q_ENUM(ReplyType)

    QModbusReply(ReplyType type, int serverAddress, QObject *parent = nullptr);
    ~QModbusReply() override;

    ReplyType type() const;
    int serverAddress() const;

    bool isFinished() const;

    QModbusDataUnit result() const;
    QModbusResponse rawResult() const;

    QString errorString() const;
    QModbusDevice::Error error() const;

    QList<QModbusDevice::IntermediateError> intermediateErrors() const;

signals:
    /*!
        This signal is emitted when the reply has finished, with or without an error. Nothing about
        the reply changes after it. Do not delete the reply in a slot connected to it; use
        deleteLater().

        \sa isFinished(), error()
    */
    void finished() { emitSignal(&QModbusReply::finished); }
    /*!
        This signal is emitted when the reply fails with \a error, just before finished().

        \sa error(), errorString()
    */
    void errorOccurred(QModbusDevice::Error error) { emitSignal(&QModbusReply::errorOccurred, error); }
    /*!
        This signal is emitted when the client receives a response for the request that it could not
        use, \a error, and keeps waiting or sends the request again.

        \sa intermediateErrors()
    */
    void intermediateErrorOccurred(QModbusDevice::IntermediateError error) {
        emitSignal(&QModbusReply::intermediateErrorOccurred, error);
    }

private:
    friend class QModbusClientPrivate;
    void setResult(const QModbusDataUnit &unit);
    void setRawResult(const QModbusResponse &response);
    void setError(QModbusDevice::Error error, const QString &errorText);
    void setFinished(bool isFinished);
    void addIntermediateError(QModbusDevice::IntermediateError error);

    std::unique_ptr<QModbusReplyPrivate> d;
};

Q_DECLARE_METATYPE(QModbusReply::ReplyType)
