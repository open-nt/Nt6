// MIT License - see LICENSE
#pragma once

#include <QtCore/qflags.h>
#include <QtCore/qglobal.h>

namespace QBluetooth {

enum class Security : quint8 {
    NoSecurity = 0x00,
    Authorization = 0x01,
    Authentication = 0x02,
    Encryption = 0x04,
    Secure = 0x08
};
Q_DECLARE_FLAGS(SecurityFlags, Security)

enum class AttAccessConstraint : quint8 {
    AttAuthorizationRequired = 0x1,
    AttAuthenticationRequired = 0x2,
    AttEncryptionRequired = 0x4
};
Q_DECLARE_FLAGS(AttAccessConstraints, AttAccessConstraint)

} // namespace QBluetooth

Q_DECLARE_OPERATORS_FOR_FLAGS(QBluetooth::SecurityFlags)
Q_DECLARE_OPERATORS_FOR_FLAGS(QBluetooth::AttAccessConstraints)

using QLowEnergyHandle = quint16;
