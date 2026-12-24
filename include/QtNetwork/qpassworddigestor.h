// MIT License - see LICENSE
#pragma once

#include <QtCore/qbytearray.h>
#include <QtCore/qcryptographichash.h>

namespace QPasswordDigestor {
QByteArray deriveKeyPbkdf1(QCryptographicHash::Algorithm algorithm, const QByteArray &password, const QByteArray &salt,
                           int iterations, quint64 dkLen);
QByteArray deriveKeyPbkdf2(QCryptographicHash::Algorithm algorithm, const QByteArray &password, const QByteArray &salt,
                           int iterations, quint64 dkLen);
} // namespace QPasswordDigestor
