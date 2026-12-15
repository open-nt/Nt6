// MIT License - see LICENSE
#include "binarycontent_p.h"

#include <QtCore/qcryptographichash.h>
#include <QtCore/qdatastream.h>

#include <algorithm>
#include <cstring>

namespace QInstaller {

namespace {

constexpr qint64 kTrailerSize = 56;
constexpr char kMagic[8] = {'N', 't', 'I', 'F', 'W', '\0', '\0', '\1'};
constexpr qint64 kChunk = 64 * 1024;

void putLe64(char *p, qint64 value) {
    auto v = static_cast<quint64>(value);
    for (int i = 0; i < 8; ++i) {
        p[i] = static_cast<char>(v & 0xFFU);
        v >>= 8;
    }
}

qint64 getLe64(const char *p) {
    quint64 v = 0;
    for (int i = 7; i >= 0; --i)
        v = (v << 8) | static_cast<uchar>(p[i]);
    return static_cast<qint64>(v);
}

} // namespace

bool BinaryContent::open(const QString &path, QString *error) {
    error->clear();
    m_index.clear();
    m_order.clear();
    if (m_file.isOpen())
        m_file.close();
    m_file.setFileName(path);
    if (!m_file.open(QIODevice::ReadOnly)) {
        *error = QStringLiteral("Cannot read ") + path + QLatin1String(": ") + m_file.errorString();
        return false;
    }
    const qint64 fileSize = m_file.size();
    if (fileSize < kTrailerSize || !m_file.seek(fileSize - kTrailerSize)) {
        m_file.close();
        return false;
    }
    const QByteArray trailer = m_file.read(kTrailerSize);
    if (trailer.size() != kTrailerSize || std::memcmp(trailer.constData() + 48, kMagic, 8) != 0) {
        m_file.close();
        return false;
    }
    const QString damaged = QStringLiteral("The installer data of ") + path + QStringLiteral(" is damaged.");
    const qint64 dataSize = getLe64(trailer.constData());
    const qint64 indexSize = getLe64(trailer.constData() + 8);
    m_stubSize = fileSize - kTrailerSize - indexSize - dataSize;
    if (dataSize < 0 || indexSize < 0 || indexSize > (1 << 28) || m_stubSize < 0 ||
        !m_file.seek(m_stubSize + dataSize)) {
        *error = damaged;
        m_file.close();
        return false;
    }
    const QByteArray index = m_file.read(indexSize);
    if (index.size() != indexSize ||
        QCryptographicHash::hash(index, QCryptographicHash::Sha256) != trailer.mid(16, 32)) {
        *error = damaged;
        m_file.close();
        return false;
    }
    QDataStream in(index);
    in.setVersion(QDataStream::Qt_6_0);
    quint32 count = 0;
    in >> count;
    for (quint32 i = 0; i < count; ++i) {
        Segment s;
        in >> s.name >> s.offset >> s.size >> s.sha256;
        if (in.status() != QDataStream::Ok || s.offset < 0 || s.size < 0 || s.offset + s.size > dataSize) {
            *error = damaged;
            m_index.clear();
            m_order.clear();
            m_file.close();
            return false;
        }
        s.offset += m_stubSize;
        m_order.append(s.name);
        m_index.insert(s.name, s);
    }
    return true;
}

QStringList BinaryContent::names() const { return m_order; }

QStringList BinaryContent::names(const QString &prefix) const {
    QStringList result;
    for (const QString &name : m_order) {
        if (name.startsWith(prefix))
            result.append(name);
    }
    return result;
}

QByteArray BinaryContent::read(const QString &name, QString *error) {
    QString dummy;
    if (error == nullptr)
        error = &dummy;
    const auto it = m_index.constFind(name);
    if (it == m_index.constEnd()) {
        *error = QStringLiteral("The installer has no ") + name;
        return QByteArray();
    }
    if (!m_file.seek(it->offset)) {
        *error = QStringLiteral("Cannot read ") + name;
        return QByteArray();
    }
    QByteArray data = m_file.read(it->size);
    if (data.size() != it->size || QCryptographicHash::hash(data, QCryptographicHash::Sha256) != it->sha256) {
        *error = QStringLiteral("The installer data is damaged: ") + name;
        return QByteArray();
    }
    return data;
}

bool BinaryContent::verify(const QString &name, QString *error) {
    const auto it = m_index.constFind(name);
    if (it == m_index.constEnd() || !m_file.seek(it->offset)) {
        *error = QStringLiteral("The installer has no ") + name;
        return false;
    }
    QCryptographicHash hash(QCryptographicHash::Sha256);
    QByteArray buffer(kChunk, Qt::Uninitialized);
    qint64 left = it->size;
    while (left > 0) {
        const qint64 got = m_file.read(buffer.data(), std::min(left, kChunk));
        if (got <= 0)
            break;
        hash.addData(buffer.constData(), got);
        left -= got;
    }
    if (left != 0 || hash.result() != it->sha256) {
        *error = QStringLiteral("The installer data is damaged: ") + name;
        return false;
    }
    return true;
}

BinaryContent::Writer::Writer(QIODevice *device) : m_device(device) {}

bool BinaryContent::Writer::addData(const QString &name, const QByteArray &data) {
    if (m_device->write(data) != data.size()) {
        m_error = QStringLiteral("Cannot write: ") + m_device->errorString();
        return false;
    }
    m_segments.append({name, m_size, data.size(), QCryptographicHash::hash(data, QCryptographicHash::Sha256)});
    m_size += data.size();
    return true;
}

bool BinaryContent::Writer::addFile(const QString &name, const QString &path) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        m_error = QStringLiteral("Cannot read ") + path + QLatin1String(": ") + file.errorString();
        return false;
    }
    QCryptographicHash hash(QCryptographicHash::Sha256);
    QByteArray buffer(kChunk, Qt::Uninitialized);
    qint64 size = 0;
    for (;;) {
        const qint64 got = file.read(buffer.data(), kChunk);
        if (got < 0) {
            m_error = QStringLiteral("Cannot read ") + path + QLatin1String(": ") + file.errorString();
            return false;
        }
        if (got == 0)
            break;
        hash.addData(buffer.constData(), got);
        if (m_device->write(buffer.constData(), got) != got) {
            m_error = QStringLiteral("Cannot write: ") + m_device->errorString();
            return false;
        }
        size += got;
    }
    m_segments.append({name, m_size, size, hash.result()});
    m_size += size;
    return true;
}

bool BinaryContent::Writer::finish() {
    QByteArray index;
    {
        QDataStream out(&index, QIODevice::WriteOnly);
        out.setVersion(QDataStream::Qt_6_0);
        out << static_cast<quint32>(m_segments.size());
        for (const Segment &s : std::as_const(m_segments))
            out << s.name << s.offset << s.size << s.sha256;
    }
    QByteArray trailer(kTrailerSize, '\0');
    putLe64(trailer.data(), m_size);
    putLe64(trailer.data() + 8, index.size());
    std::memcpy(trailer.data() + 16, QCryptographicHash::hash(index, QCryptographicHash::Sha256).constData(), 32);
    std::memcpy(trailer.data() + 48, kMagic, 8);
    if (m_device->write(index) != index.size() || m_device->write(trailer) != trailer.size()) {
        m_error = QStringLiteral("Cannot write: ") + m_device->errorString();
        return false;
    }
    return true;
}

} // namespace QInstaller
