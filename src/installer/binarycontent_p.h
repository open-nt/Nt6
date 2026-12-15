// MIT License - see LICENSE
//
// The payload of an installer: named segments behind the installer stub, or alone in maintenancetool.dat.
//
//     [stub] [segment data ...] [index] [trailer]
//
// The trailer is 56 bytes: the size of the segment data and of the index (two little-endian 64-bit numbers), the
// SHA-256 of the index, and the magic "NtIFW\0\0\1". The index (QDataStream, Qt_6_0) lists each segment's name, its
// offset from the start of the segment data, its size and its SHA-256. Offsets are relative, so the same payload
// works behind any stub.
#pragma once

#include <QtCore/qbytearray.h>
#include <QtCore/qfile.h>
#include <QtCore/qhash.h>
#include <QtCore/qlist.h>
#include <QtCore/qstring.h>
#include <QtCore/qstringlist.h>

namespace QInstaller {

class BinaryContent {
public:
    struct Segment {
        QString name;
        qint64 offset = 0; // from the start of the file, once read
        qint64 size = 0;
        QByteArray sha256;
    };

    // Returns false with an empty error when the file has no payload.
    bool open(const QString &path, QString *error);
    bool isOpen() const { return m_file.isOpen(); }
    void close() { m_file.close(); }
    QString fileName() const { return m_file.fileName(); }

    qint64 stubSize() const { return m_stubSize; }
    QStringList names() const;
    QStringList names(const QString &prefix) const;
    bool contains(const QString &name) const { return m_index.contains(name); }
    Segment segment(const QString &name) const { return m_index.value(name); }
    QIODevice *device() { return &m_file; }

    // Reads a whole segment and checks its SHA-256.
    QByteArray read(const QString &name, QString *error = nullptr);
    // Checks the SHA-256 of a segment without keeping it in memory.
    bool verify(const QString &name, QString *error);

    class Writer {
    public:
        // The device stands where the segment data starts (the end of the stub).
        explicit Writer(QIODevice *device);
        bool addData(const QString &name, const QByteArray &data);
        bool addFile(const QString &name, const QString &path);
        bool finish();
        QString errorString() const { return m_error; }

    private:
        QIODevice *m_device;
        QList<Segment> m_segments;
        qint64 m_size = 0;
        QString m_error;
    };

private:
    QFile m_file;
    QHash<QString, Segment> m_index;
    QStringList m_order;
    qint64 m_stubSize = 0;
};

} // namespace QInstaller
