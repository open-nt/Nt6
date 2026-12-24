// MIT License - see LICENSE

#include <QtNetwork/qpassworddigestor.h>

/*!
    \namespace QPasswordDigestor
    \inmodule QtNetwork
    \since 5.12
    \brief The QPasswordDigestor namespace contains functions which you can use to generate hashes or keys.

    The functions derive a key of a chosen length from a password and a salt
    with PBKDF1 or PBKDF2 (RFC 8018), repeating the hash \c iterations times
    to slow down guessing.

    \code
    const QByteArray key = QPasswordDigestor::deriveKeyPbkdf2(QCryptographicHash::Sha256, password, salt,
                                                              100000, 32);
    \endcode

    \differences
    None.
    \enddifferences
*/

/*!
    Returns a key of \a dkLen bytes derived from \a password and \a salt with
    PBKDF1 (RFC 8018, section 5.1), hashing \a iterations times with
    \a algorithm. PBKDF1 is defined for QCryptographicHash::Md4,
    QCryptographicHash::Md5 and QCryptographicHash::Sha1 only, and cannot make
    a key longer than the hash; in those cases, and when \a iterations is not
    positive, an empty QByteArray is returned. Prefer deriveKeyPbkdf2() for new
    code.
*/
QByteArray QPasswordDigestor::deriveKeyPbkdf1(QCryptographicHash::Algorithm algorithm, const QByteArray &password,
                                              const QByteArray &salt, int iterations, quint64 dkLen) {
    if (algorithm != QCryptographicHash::Md4 && algorithm != QCryptographicHash::Md5 &&
        algorithm != QCryptographicHash::Sha1)
        return QByteArray();
    const int hashLength = QCryptographicHash::hashLength(algorithm);
    if (iterations <= 0 || hashLength <= 0 || dkLen > quint64(hashLength))
        return QByteArray();
    QByteArray key = QCryptographicHash::hash(password + salt, algorithm);
    for (int i = 1; i < iterations; ++i)
        key = QCryptographicHash::hash(key, algorithm);
    return key.left(qsizetype(dkLen));
}

/*!
    Returns a key of \a dkLen bytes derived from \a password and \a salt with
    PBKDF2 (RFC 8018, section 5.2), using HMAC with \a algorithm as the
    pseudorandom function and \a iterations rounds. Returns an empty
    QByteArray if \a iterations is not positive, \a algorithm cannot be used
    with HMAC, or \a dkLen is longer than PBKDF2 allows.
*/
QByteArray QPasswordDigestor::deriveKeyPbkdf2(QCryptographicHash::Algorithm algorithm, const QByteArray &password,
                                              const QByteArray &salt, int iterations, quint64 dkLen) {
    const int hashLength = QCryptographicHash::hashLength(algorithm);
    if (iterations <= 0 || hashLength <= 0 || dkLen > quint64(0xffffffffu) * quint64(hashLength))
        return QByteArray();
    QByteArray key;
    key.reserve(qsizetype(dkLen));
    for (quint32 block = 1; quint64(key.size()) < dkLen; ++block) {
        QByteArray index(4, '\0');
        index[0] = char((block >> 24) & 0xff);
        index[1] = char((block >> 16) & 0xff);
        index[2] = char((block >> 8) & 0xff);
        index[3] = char(block & 0xff);
        QByteArray u = QMessageAuthenticationCode::hash(salt + index, password, algorithm);
        if (u.isEmpty())
            return QByteArray();
        QByteArray t = u;
        for (int i = 1; i < iterations; ++i) {
            u = QMessageAuthenticationCode::hash(u, password, algorithm);
            for (qsizetype j = 0; j < t.size(); ++j)
                t[j] = char(t[j] ^ u[j]);
        }
        key += t;
    }
    key.truncate(qsizetype(dkLen));
    return key;
}
