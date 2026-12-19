// MIT License - see LICENSE
#pragma once

#include <QtCore/qbytearray.h>
#include <QtCore/qbytearrayview.h>
#include <QtGrpc/qtgrpcnamespace.h>
#include <QtProtobuf/qabstractprotobufserializer.h>

#include <memory>

class QGrpcSerializationFormat {
public:
    QGrpcSerializationFormat(QtGrpc::SerializationFormat format = {});
    QGrpcSerializationFormat(QByteArrayView suffix, std::shared_ptr<QAbstractProtobufSerializer> serializer);

    QByteArray suffix() const noexcept { return m_suffix; }
    std::shared_ptr<QAbstractProtobufSerializer> serializer() const { return m_serializer; }

private:
    QByteArray m_suffix;
    std::shared_ptr<QAbstractProtobufSerializer> m_serializer;
};
