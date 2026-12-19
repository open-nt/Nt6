// MIT License - see LICENSE
#pragma once

#include <QtCore/qbytearray.h>
#include <QtCore/qhash.h>
#include <QtCore/qobject.h>
#include <QtCore/qstring.h>
#include <QtGrpc/qgrpcstatus.h>
#include <QtProtobuf/qabstractprotobufserializer.h>
#include <QtProtobuf/qprotobufmessage.h>

#include <memory>
#include <optional>
#include <type_traits>

class QGrpcOperationContext;

class QGrpcOperation : public QObject {
    Q_OBJECT
public:
    ~QGrpcOperation() override;

    template <typename T, std::enable_if_t<std::is_base_of_v<QProtobufMessage, T>, bool> = true>
    std::optional<T> read() const {
        std::optional<T> message(T{});
        if (!read(&*message))
            message.reset();
        return message;
    }
    bool read(QProtobufMessage *message) const;

    QAbstractProtobufSerializer::Error deserializationError() const { return m_error; }
    QString deserializationErrorString() const { return m_errorString; }

    const QHash<QByteArray, QByteArray> &metadata() const & noexcept;
    QLatin1StringView method() const noexcept;
    bool isFinished() const noexcept { return m_finished; }

Q_SIGNALS:
    void finished(const QGrpcStatus &status);

public Q_SLOTS:
    void cancel();

protected:
    explicit QGrpcOperation(std::shared_ptr<QGrpcOperationContext> operationContext, QObject *parent = nullptr);

    const QGrpcOperationContext &context() const & { return *m_context; }
    QGrpcOperationContext &context() & { return *m_context; }

    // Serializes `message` with the serializer of the operation, for writeMessage() of the streams.
    QByteArray serializeMessage(const QProtobufMessage &message) const;

private:
    void onMessage(const QByteArray &data);
    void onFinished(const QGrpcStatus &status);
    virtual void messageArrived();

    std::shared_ptr<QGrpcOperationContext> m_context;
    QByteArray m_data;
    bool m_finished = false;
    mutable QAbstractProtobufSerializer::Error m_error = QAbstractProtobufSerializer::Error::None;
    mutable QString m_errorString;
};
