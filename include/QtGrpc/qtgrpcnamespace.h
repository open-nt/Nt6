// MIT License - see LICENSE
#pragma once

#include <QtCore/qglobal.h>

namespace QtGrpc {

enum class StatusCode : quint8 {
    Ok = 0,
    Cancelled = 1,
    Unknown = 2,
    InvalidArgument = 3,
    DeadlineExceeded = 4,
    NotFound = 5,
    AlreadyExists = 6,
    PermissionDenied = 7,
    ResourceExhausted = 8,
    FailedPrecondition = 9,
    Aborted = 10,
    OutOfRange = 11,
    Unimplemented = 12,
    Internal = 13,
    Unavailable = 14,
    DataLoss = 15,
    Unauthenticated = 16,
};

enum class RpcType : quint8 { UnaryCall, ServerStreaming, ClientStreaming, BidiStreaming };

enum class SerializationFormat : quint8 { Default = 0, Protobuf, Json };

} // namespace QtGrpc
