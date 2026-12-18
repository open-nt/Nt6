// MIT License - see LICENSE
#pragma once

#include <QtCore/qmetatype.h>
#include <QtCore/qstring.h>
#include <QtGrpc/qtgrpcnamespace.h>

class QDebug;

class QGrpcStatus {
public:
    QGrpcStatus(QtGrpc::StatusCode code = {}, const QString &message = QString());

    QtGrpc::StatusCode code() const noexcept { return m_code; }
    const QString &message() const & noexcept { return m_message; }
    bool isOk() const noexcept { return m_code == QtGrpc::StatusCode::Ok; }

    friend bool operator==(const QGrpcStatus &status, QtGrpc::StatusCode code) noexcept {
        return status.m_code == code;
    }
    friend bool operator!=(const QGrpcStatus &status, QtGrpc::StatusCode code) noexcept {
        return status.m_code != code;
    }
    friend bool operator==(QtGrpc::StatusCode code, const QGrpcStatus &status) noexcept {
        return status.m_code == code;
    }
    friend bool operator!=(QtGrpc::StatusCode code, const QGrpcStatus &status) noexcept {
        return status.m_code != code;
    }
    friend bool operator==(const QGrpcStatus &a, const QGrpcStatus &b) noexcept {
        return a.m_code == b.m_code && a.m_message == b.m_message;
    }
    friend bool operator!=(const QGrpcStatus &a, const QGrpcStatus &b) noexcept { return !(a == b); }

private:
    QtGrpc::StatusCode m_code;
    QString m_message;
};

QDebug operator<<(QDebug debug, const QGrpcStatus &status);

Q_DECLARE_METATYPE(QGrpcStatus)
