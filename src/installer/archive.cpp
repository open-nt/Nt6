// MIT License - see LICENSE
#include "archive_p.h"

#include <QtCore/qbytearray.h>
#include <QtCore/qdatetime.h>
#include <QtCore/qdir.h>
#include <QtCore/qfile.h>
#include <QtCore/qfileinfo.h>
#include <QtCore/qset.h>

#include <algorithm>
#include <cstring>
#include <memory>

#ifdef NT_HAVE_ZLIB
#include <zlib.h>
#endif
#ifdef NT_HAVE_LZMA
#include <lzma.h>
#endif
#ifdef NT_HAVE_ZSTD
#include <zstd.h>
#endif

namespace QInstaller {

namespace {

constexpr qint64 kChunk = 64 * 1024;
constexpr qint64 kTarBlock = 512;

QString tr(const char *text) { return QString::fromUtf8(text); }

uint modeOf(QFileInfo::Permissions p) {
    uint mode = 0;
    if (p & QFileInfo::ReadOwner)
        mode |= 0400;
    if (p & QFileInfo::WriteOwner)
        mode |= 0200;
    if (p & QFileInfo::ExeOwner)
        mode |= 0100;
    if (p & QFileInfo::ReadGroup)
        mode |= 0040;
    if (p & QFileInfo::WriteGroup)
        mode |= 0020;
    if (p & QFileInfo::ExeGroup)
        mode |= 0010;
    if (p & QFileInfo::ReadOther)
        mode |= 0004;
    if (p & QFileInfo::WriteOther)
        mode |= 0002;
    if (p & QFileInfo::ExeOther)
        mode |= 0001;
    return mode;
}

QFile::Permissions permissionsOf(uint mode) {
    QFile::Permissions p;
    if (mode & 0400)
        p |= QFile::ReadOwner | QFile::ReadUser;
    if (mode & 0200)
        p |= QFile::WriteOwner | QFile::WriteUser;
    if (mode & 0100)
        p |= QFile::ExeOwner | QFile::ExeUser;
    if (mode & 0040)
        p |= QFile::ReadGroup;
    if (mode & 0020)
        p |= QFile::WriteGroup;
    if (mode & 0010)
        p |= QFile::ExeGroup;
    if (mode & 0004)
        p |= QFile::ReadOther;
    if (mode & 0002)
        p |= QFile::WriteOther;
    if (mode & 0001)
        p |= QFile::ExeOther;
    return p;
}

// ---- Streams -------------------------------------------------------------------------------------------------------

class In {
public:
    virtual ~In() = default;
    // Returns the number of bytes read, 0 at the end, -1 on error.
    virtual qint64 read(char *data, qint64 max) = 0;

    bool readExactly(char *data, qint64 n) {
        while (n > 0) {
            const qint64 got = read(data, n);
            if (got <= 0)
                return false;
            data += got;
            n -= got;
        }
        return true;
    }
    bool skip(qint64 n) {
        char buffer[4096];
        while (n > 0) {
            const qint64 got = read(buffer, std::min<qint64>(n, static_cast<qint64>(sizeof buffer)));
            if (got <= 0)
                return false;
            n -= got;
        }
        return true;
    }

    QString error;
};

class RawIn : public In {
public:
    explicit RawIn(const Archive::Source &source) : m_source(source) {
        if (m_source.size < 0)
            m_source.size = m_source.device->size() - m_source.offset;
    }
    qint64 read(char *data, qint64 max) override {
        const qint64 n = std::min(max, m_source.size - m_pos);
        if (n <= 0)
            return 0;
        if (!m_source.device->seek(m_source.offset + m_pos)) {
            error = tr("Cannot seek in the archive.");
            return -1;
        }
        const qint64 got = m_source.device->read(data, n);
        if (got < 0) {
            error = tr("Cannot read the archive: ") + m_source.device->errorString();
            return -1;
        }
        m_pos += got;
        return got;
    }

private:
    Archive::Source m_source;
    qint64 m_pos = 0;
};

class Out {
public:
    virtual ~Out() = default;
    virtual bool write(const char *data, qint64 n) = 0;
    virtual bool finish() = 0;
    QString error;
};

class RawOut : public Out {
public:
    explicit RawOut(QIODevice *device) : m_device(device) {}
    bool write(const char *data, qint64 n) override {
        if (m_device->write(data, n) != n) {
            error = tr("Cannot write the archive: ") + m_device->errorString();
            return false;
        }
        return true;
    }
    bool finish() override { return true; }

private:
    QIODevice *m_device;
};

#ifdef NT_HAVE_ZLIB
// windowBits: 15 + 16 for gzip, -15 for the raw deflate of zip.
class Deflater {
public:
    Deflater(int level, int windowBits) : m_buffer(kChunk, Qt::Uninitialized) {
        std::memset(&m_z, 0, sizeof m_z);
        m_ok = deflateInit2(&m_z, level < 0 ? Z_DEFAULT_COMPRESSION : std::min(level, 9), Z_DEFLATED, windowBits, 8,
                            Z_DEFAULT_STRATEGY) == Z_OK;
    }
    ~Deflater() {
        if (m_ok)
            deflateEnd(&m_z);
    }
    Deflater(const Deflater &) = delete;
    Deflater &operator=(const Deflater &) = delete;

    bool run(const char *data, qint64 n, bool finish, Out &sink) {
        if (!m_ok)
            return false;
        m_z.next_in = reinterpret_cast<Bytef *>(const_cast<char *>(data));
        m_z.avail_in = static_cast<uInt>(n);
        for (;;) {
            m_z.next_out = reinterpret_cast<Bytef *>(m_buffer.data());
            m_z.avail_out = static_cast<uInt>(m_buffer.size());
            const int rc = deflate(&m_z, finish ? Z_FINISH : Z_NO_FLUSH);
            if (rc == Z_STREAM_ERROR)
                return false;
            const qint64 produced = m_buffer.size() - static_cast<qint64>(m_z.avail_out);
            if (produced > 0 && !sink.write(m_buffer.constData(), produced))
                return false;
            if (finish ? rc == Z_STREAM_END : m_z.avail_in == 0 && m_z.avail_out != 0)
                return true;
        }
    }

private:
    z_stream m_z;
    QByteArray m_buffer;
    bool m_ok = false;
};

class Inflater {
public:
    explicit Inflater(int windowBits) : m_buffer(kChunk, Qt::Uninitialized) {
        std::memset(&m_z, 0, sizeof m_z);
        m_ok = inflateInit2(&m_z, windowBits) == Z_OK;
    }
    ~Inflater() {
        if (m_ok)
            inflateEnd(&m_z);
    }
    Inflater(const Inflater &) = delete;
    Inflater &operator=(const Inflater &) = delete;

    qint64 read(char *data, qint64 max, In &source, QString *error) {
        if (!m_ok) {
            *error = tr("Cannot start zlib.");
            return -1;
        }
        if (m_done || max <= 0)
            return 0;
        m_z.next_out = reinterpret_cast<Bytef *>(data);
        m_z.avail_out = static_cast<uInt>(std::min<qint64>(max, 1 << 30));
        const uInt wanted = m_z.avail_out;
        while (m_z.avail_out == wanted) {
            if (m_z.avail_in == 0) {
                const qint64 got = source.read(m_buffer.data(), m_buffer.size());
                if (got < 0) {
                    *error = source.error;
                    return -1;
                }
                if (got == 0) {
                    *error = tr("The compressed data ends too early.");
                    return -1;
                }
                m_z.next_in = reinterpret_cast<Bytef *>(m_buffer.data());
                m_z.avail_in = static_cast<uInt>(got);
            }
            const int rc = inflate(&m_z, Z_NO_FLUSH);
            if (rc == Z_STREAM_END) {
                m_done = true;
                break;
            }
            if (rc != Z_OK) {
                *error = tr("The compressed data is damaged.");
                return -1;
            }
        }
        return static_cast<qint64>(wanted - m_z.avail_out);
    }

private:
    z_stream m_z;
    QByteArray m_buffer;
    bool m_ok = false;
    bool m_done = false;
};

class GzipIn : public In {
public:
    explicit GzipIn(std::unique_ptr<In> source) : m_source(std::move(source)), m_inflater(15 + 16) {}
    qint64 read(char *data, qint64 max) override { return m_inflater.read(data, max, *m_source, &error); }

private:
    std::unique_ptr<In> m_source;
    Inflater m_inflater;
};

class GzipOut : public Out {
public:
    GzipOut(Out *sink, int level) : m_sink(sink), m_deflater(level, 15 + 16) {}
    bool write(const char *data, qint64 n) override { return check(m_deflater.run(data, n, false, *m_sink)); }
    bool finish() override { return check(m_deflater.run(nullptr, 0, true, *m_sink)); }

private:
    bool check(bool ok) {
        if (!ok)
            error = m_sink->error.isEmpty() ? tr("Cannot compress with zlib.") : m_sink->error;
        return ok;
    }
    Out *m_sink;
    Deflater m_deflater;
};
#endif // NT_HAVE_ZLIB

#ifdef NT_HAVE_LZMA
class XzIn : public In {
public:
    explicit XzIn(std::unique_ptr<In> source) : m_source(std::move(source)), m_buffer(kChunk, Qt::Uninitialized) {
        m_ok = lzma_stream_decoder(&m_z, UINT64_MAX, LZMA_CONCATENATED) == LZMA_OK;
    }
    ~XzIn() override { lzma_end(&m_z); }
    XzIn(const XzIn &) = delete;
    XzIn &operator=(const XzIn &) = delete;

    qint64 read(char *data, qint64 max) override {
        if (!m_ok) {
            error = tr("Cannot start liblzma.");
            return -1;
        }
        if (m_done || max <= 0)
            return 0;
        m_z.next_out = reinterpret_cast<uint8_t *>(data);
        m_z.avail_out = static_cast<size_t>(max);
        while (m_z.avail_out == static_cast<size_t>(max)) {
            if (m_z.avail_in == 0 && !m_inputEnded) {
                const qint64 got = m_source->read(m_buffer.data(), m_buffer.size());
                if (got < 0) {
                    error = m_source->error;
                    return -1;
                }
                if (got == 0)
                    m_inputEnded = true;
                m_z.next_in = reinterpret_cast<const uint8_t *>(m_buffer.constData());
                m_z.avail_in = static_cast<size_t>(got);
            }
            const lzma_ret rc = lzma_code(&m_z, m_inputEnded ? LZMA_FINISH : LZMA_RUN);
            if (rc == LZMA_STREAM_END) {
                m_done = true;
                break;
            }
            if (rc != LZMA_OK) {
                error = tr("The xz data is damaged.");
                return -1;
            }
        }
        return max - static_cast<qint64>(m_z.avail_out);
    }

private:
    std::unique_ptr<In> m_source;
    lzma_stream m_z = LZMA_STREAM_INIT;
    QByteArray m_buffer;
    bool m_ok = false;
    bool m_inputEnded = false;
    bool m_done = false;
};

class XzOut : public Out {
public:
    XzOut(Out *sink, int level) : m_sink(sink), m_buffer(kChunk, Qt::Uninitialized) {
        m_ok = lzma_easy_encoder(&m_z, level < 0 ? 6U : static_cast<uint32_t>(std::min(level, 9)), LZMA_CHECK_CRC64) ==
               LZMA_OK;
    }
    ~XzOut() override { lzma_end(&m_z); }
    XzOut(const XzOut &) = delete;
    XzOut &operator=(const XzOut &) = delete;

    bool write(const char *data, qint64 n) override { return run(data, n, LZMA_RUN); }
    bool finish() override { return run(nullptr, 0, LZMA_FINISH); }

private:
    bool run(const char *data, qint64 n, lzma_action action) {
        if (!m_ok) {
            error = tr("Cannot start liblzma.");
            return false;
        }
        m_z.next_in = reinterpret_cast<const uint8_t *>(data);
        m_z.avail_in = static_cast<size_t>(n);
        for (;;) {
            m_z.next_out = reinterpret_cast<uint8_t *>(m_buffer.data());
            m_z.avail_out = static_cast<size_t>(m_buffer.size());
            const lzma_ret rc = lzma_code(&m_z, action);
            if (rc != LZMA_OK && rc != LZMA_STREAM_END) {
                error = tr("Cannot compress with liblzma.");
                return false;
            }
            const qint64 produced = m_buffer.size() - static_cast<qint64>(m_z.avail_out);
            if (produced > 0 && !m_sink->write(m_buffer.constData(), produced)) {
                error = m_sink->error;
                return false;
            }
            if (action == LZMA_FINISH ? rc == LZMA_STREAM_END : m_z.avail_in == 0 && m_z.avail_out != 0)
                return true;
        }
    }
    Out *m_sink;
    lzma_stream m_z = LZMA_STREAM_INIT;
    QByteArray m_buffer;
    bool m_ok = false;
};
#endif // NT_HAVE_LZMA

#ifdef NT_HAVE_ZSTD
class ZstdIn : public In {
public:
    explicit ZstdIn(std::unique_ptr<In> source)
        : m_source(std::move(source)), m_stream(ZSTD_createDStream()), m_buffer(kChunk, Qt::Uninitialized) {}
    ~ZstdIn() override { ZSTD_freeDStream(m_stream); }
    ZstdIn(const ZstdIn &) = delete;
    ZstdIn &operator=(const ZstdIn &) = delete;

    qint64 read(char *data, qint64 max) override {
        if (m_stream == nullptr) {
            error = tr("Cannot start Zstandard.");
            return -1;
        }
        ZSTD_outBuffer out = {data, static_cast<size_t>(max), 0};
        while (out.pos == 0 && max > 0) {
            if (m_in.pos == m_in.size) {
                const qint64 got = m_source->read(m_buffer.data(), m_buffer.size());
                if (got < 0) {
                    error = m_source->error;
                    return -1;
                }
                if (got == 0) {
                    if (m_midFrame) {
                        error = tr("The Zstandard data ends too early.");
                        return -1;
                    }
                    return 0;
                }
                m_in = {m_buffer.constData(), static_cast<size_t>(got), 0};
            }
            const size_t rc = ZSTD_decompressStream(m_stream, &out, &m_in);
            if (ZSTD_isError(rc) != 0U) {
                error = tr("The Zstandard data is damaged.");
                return -1;
            }
            m_midFrame = rc != 0;
        }
        return static_cast<qint64>(out.pos);
    }

private:
    std::unique_ptr<In> m_source;
    ZSTD_DStream *m_stream;
    QByteArray m_buffer;
    ZSTD_inBuffer m_in = {nullptr, 0, 0};
    bool m_midFrame = false;
};

class ZstdOut : public Out {
public:
    ZstdOut(Out *sink, int level) : m_sink(sink), m_stream(ZSTD_createCStream()), m_buffer(kChunk, Qt::Uninitialized) {
        if (m_stream != nullptr)
            ZSTD_initCStream(m_stream, level < 0 ? 3 : level);
    }
    ~ZstdOut() override { ZSTD_freeCStream(m_stream); }
    ZstdOut(const ZstdOut &) = delete;
    ZstdOut &operator=(const ZstdOut &) = delete;

    bool write(const char *data, qint64 n) override { return run(data, n, ZSTD_e_continue); }
    bool finish() override { return run(nullptr, 0, ZSTD_e_end); }

private:
    bool run(const char *data, qint64 n, ZSTD_EndDirective mode) {
        if (m_stream == nullptr) {
            error = tr("Cannot start Zstandard.");
            return false;
        }
        ZSTD_inBuffer in = {data, static_cast<size_t>(n), 0};
        for (;;) {
            ZSTD_outBuffer out = {m_buffer.data(), static_cast<size_t>(m_buffer.size()), 0};
            const size_t rc = ZSTD_compressStream2(m_stream, &out, &in, mode);
            if (ZSTD_isError(rc) != 0U) {
                error = tr("Cannot compress with Zstandard.");
                return false;
            }
            if (out.pos > 0 && !m_sink->write(m_buffer.constData(), static_cast<qint64>(out.pos))) {
                error = m_sink->error;
                return false;
            }
            if (mode == ZSTD_e_end ? rc == 0 : in.pos == in.size)
                return true;
        }
    }
    Out *m_sink;
    ZSTD_CStream *m_stream;
    QByteArray m_buffer;
};
#endif // NT_HAVE_ZSTD

std::unique_ptr<In> openIn(const Archive::Source &source, Archive::Format format) {
    auto raw = std::make_unique<RawIn>(source);
    switch (format) {
    case Archive::Tar:
        return raw;
#ifdef NT_HAVE_ZLIB
    case Archive::TarGz:
        return std::make_unique<GzipIn>(std::move(raw));
#endif
#ifdef NT_HAVE_LZMA
    case Archive::TarXz:
        return std::make_unique<XzIn>(std::move(raw));
#endif
#ifdef NT_HAVE_ZSTD
    case Archive::TarZst:
        return std::make_unique<ZstdIn>(std::move(raw));
#endif
    default:
        return nullptr;
    }
}

std::unique_ptr<Out> openOut(Out *sink, Archive::Format format, int level) {
    Q_UNUSED(level)
    switch (format) {
#ifdef NT_HAVE_ZLIB
    case Archive::TarGz:
        return std::make_unique<GzipOut>(sink, level);
#endif
#ifdef NT_HAVE_LZMA
    case Archive::TarXz:
        return std::make_unique<XzOut>(sink, level);
#endif
#ifdef NT_HAVE_ZSTD
    case Archive::TarZst:
        return std::make_unique<ZstdOut>(sink, level);
#endif
    default:
        Q_UNUSED(sink)
        return nullptr;
    }
}

// ---- What goes into an archive -------------------------------------------------------------------------------------

struct InputEntry {
    Archive::Entry entry;
    QString filePath; // on disk
};

Archive::Entry entryOf(const QFileInfo &info, const QString &path) {
    Archive::Entry e;
    e.path = path;
    e.mtime = info.lastModified().toSecsSinceEpoch();
    if (info.isSymLink()) {
        e.isSymLink = true;
        e.linkTarget = info.readSymLink();
        e.mode = 0777;
    } else if (info.isDir()) {
        e.isDir = true;
        e.mode = modeOf(info.permissions());
    } else {
        e.size = info.size();
        e.mode = modeOf(info.permissions());
    }
    return e;
}

void collect(const QFileInfo &info, const QString &path, QList<InputEntry> *out) {
    out->append({entryOf(info, path), info.absoluteFilePath()});
    if (info.isSymLink() || !info.isDir())
        return;
    const QFileInfoList children =
        QDir(info.absoluteFilePath())
            .entryInfoList(QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot, QDir::Name);
    for (const QFileInfo &child : children)
        collect(child, path + QLatin1Char('/') + child.fileName(), out);
}

bool collectSources(const QStringList &sources, QList<InputEntry> *out, QString *error) {
    for (const QString &source : sources) {
        const QFileInfo info(source);
        if (!info.exists() && !info.isSymLink()) {
            *error = tr("No such file or directory: ") + source;
            return false;
        }
        QString name = info.fileName();
        if (name.isEmpty()) // "dir/"
            name = QFileInfo(QDir::cleanPath(info.absoluteFilePath())).fileName();
        collect(QFileInfo(QDir::cleanPath(info.absoluteFilePath())), name, out);
    }
    return true;
}

// ---- Tar -----------------------------------------------------------------------------------------------------------

void putOctal(char *field, int width, quint64 value) {
    // width includes the terminating NUL
    for (int i = width - 2; i >= 0; --i) {
        field[i] = static_cast<char>('0' + (value & 7U));
        value >>= 3;
    }
    field[width - 1] = '\0';
}

QByteArray tarHeader(const QByteArray &name, char type, qint64 size, qint64 mtime, uint mode, const QByteArray &link) {
    QByteArray h(kTarBlock, '\0');
    char *p = h.data();
    std::memcpy(p, name.constData(), static_cast<size_t>(std::min<qsizetype>(name.size(), 100)));
    putOctal(p + 100, 8, mode);
    putOctal(p + 108, 8, 0);
    putOctal(p + 116, 8, 0);
    putOctal(p + 124, 12, static_cast<quint64>(size < (qint64(1) << 33) ? size : 0));
    putOctal(p + 136, 12, static_cast<quint64>(std::max<qint64>(mtime, 0)));
    std::memset(p + 148, ' ', 8);
    p[156] = type;
    std::memcpy(p + 157, link.constData(), static_cast<size_t>(std::min<qsizetype>(link.size(), 100)));
    static const char magic[8] = {'u', 's', 't', 'a', 'r', '\0', '0', '0'}; // "ustar", NUL, version "00"
    std::memcpy(p + 257, magic, sizeof magic);
    uint sum = 0;
    for (qsizetype i = 0; i < kTarBlock; ++i)
        sum += static_cast<uchar>(p[i]);
    putOctal(p + 148, 7, sum);
    p[155] = ' ';
    return h;
}

QByteArray paxRecord(const QByteArray &key, const QByteArray &value) {
    // "<length> <key>=<value>\n", where the length counts itself
    const qsizetype rest = key.size() + value.size() + 3;
    qsizetype length = rest + 1;
    while (QByteArray::number(length).size() + rest != length)
        length = QByteArray::number(length).size() + rest;
    return QByteArray::number(length) + ' ' + key + '=' + value + '\n';
}

bool writePadding(Out &out, qint64 size) {
    static const char zeros[kTarBlock] = {};
    const qint64 rest = size % kTarBlock;
    return rest == 0 || out.write(zeros, kTarBlock - rest);
}

bool writeTar(Out &out, const QList<InputEntry> &entries, QString *error) {
    QByteArray buffer(kChunk, Qt::Uninitialized);
    for (const InputEntry &input : entries) {
        const Archive::Entry &e = input.entry;
        QByteArray name = e.path.toUtf8();
        if (e.isDir)
            name += '/';
        const QByteArray link = e.linkTarget.toUtf8();
        QByteArray pax;
        if (name.size() > 100)
            pax += paxRecord("path", name);
        if (link.size() > 100)
            pax += paxRecord("linkpath", link);
        if (e.size >= (qint64(1) << 33))
            pax += paxRecord("size", QByteArray::number(e.size));
        if (!pax.isEmpty()) {
            const QByteArray paxName = "PaxHeaders/" + name.right(80);
            if (!out.write(tarHeader(paxName, 'x', pax.size(), e.mtime, 0644, {}).constData(), kTarBlock) ||
                !out.write(pax.constData(), pax.size()) || !writePadding(out, pax.size())) {
                *error = out.error;
                return false;
            }
        }
        const char type = e.isSymLink ? '2' : e.isDir ? '5' : '0';
        if (!out.write(tarHeader(name, type, e.size, e.mtime, e.mode, link).constData(), kTarBlock)) {
            *error = out.error;
            return false;
        }
        if (type != '0')
            continue;
        QFile file(input.filePath);
        if (!file.open(QIODevice::ReadOnly)) {
            *error = tr("Cannot read ") + input.filePath + QLatin1String(": ") + file.errorString();
            return false;
        }
        qint64 left = e.size;
        while (left > 0) {
            const qint64 got = file.read(buffer.data(), std::min(left, kChunk));
            if (got <= 0) {
                *error = tr("Cannot read ") + input.filePath + tr(": the file changed while it was read.");
                return false;
            }
            if (!out.write(buffer.constData(), got)) {
                *error = out.error;
                return false;
            }
            left -= got;
        }
        if (!writePadding(out, e.size)) {
            *error = out.error;
            return false;
        }
    }
    const QByteArray end(2 * kTarBlock, '\0');
    if (!out.write(end.constData(), end.size())) {
        *error = out.error;
        return false;
    }
    return true;
}

qint64 tarNumber(const char *field, int width) {
    const auto *u = reinterpret_cast<const uchar *>(field);
    if ((u[0] & 0x80U) != 0) { // base 256, as GNU tar writes large numbers
        quint64 value = u[0] & 0x7FU;
        for (int i = 1; i < width; ++i)
            value = (value << 8) | u[i];
        return static_cast<qint64>(value);
    }
    qint64 value = 0;
    for (int i = 0; i < width; ++i) {
        const char c = field[i];
        if (c == ' ' && value == 0)
            continue;
        if (c < '0' || c > '7')
            break;
        value = value * 8 + (c - '0');
    }
    return value;
}

QByteArray tarString(const char *field, int width) {
    return QByteArray(field, static_cast<qsizetype>(qstrnlen(field, static_cast<size_t>(width))));
}

// Reads the entries of a tar stream. The handler gets each entry and a function that reads its content; what the
// handler leaves unread is skipped.
using ContentReader = std::function<qint64(char *, qint64)>;
using EntryHandler = std::function<bool(const Archive::Entry &, const ContentReader &)>;

bool readTar(In &in, const EntryHandler &handler, QString *error) {
    QByteArray longName, longLink, paxPath, paxLink;
    qint64 paxSize = -1;
    qint64 paxMtime = -1;
    char h[kTarBlock];
    for (;;) {
        const qint64 first = in.read(h, 1);
        if (first == 0)
            return true; // the end without the two empty blocks: accepted
        if (first < 0 || !in.readExactly(h + 1, kTarBlock - 1)) {
            *error = in.error.isEmpty() ? tr("The archive ends in the middle of an entry.") : in.error;
            return false;
        }
        if (std::all_of(h, h + kTarBlock, [](char c) { return c == '\0'; }))
            return true;
        uint sum = 0;
        for (int i = 0; i < kTarBlock; ++i)
            sum += (i >= 148 && i < 156) ? uint(' ') : static_cast<uchar>(h[i]);
        if (static_cast<qint64>(sum) != tarNumber(h + 148, 8)) {
            *error = tr("The archive is damaged: wrong checksum of a tar header.");
            return false;
        }
        qint64 size = tarNumber(h + 124, 12);
        if (size < 0) {
            *error = tr("The archive is damaged: wrong size of an entry.");
            return false;
        }
        const char type = h[156];
        const qint64 padded = (size + kTarBlock - 1) / kTarBlock * kTarBlock;

        if (type == 'x' || type == 'g' || type == 'L' || type == 'K') {
            if (size > 1024 * 1024) {
                *error = tr("The archive is damaged: a header of an entry is too large.");
                return false;
            }
            QByteArray data(size, Qt::Uninitialized);
            if (!in.readExactly(data.data(), size) || !in.skip(padded - size)) {
                *error = in.error.isEmpty() ? tr("The archive ends in the middle of an entry.") : in.error;
                return false;
            }
            if (type == 'L') {
                longName = tarString(data.constData(), static_cast<int>(data.size()));
            } else if (type == 'K') {
                longLink = tarString(data.constData(), static_cast<int>(data.size()));
            } else if (type == 'x') {
                qsizetype pos = 0;
                while (pos < data.size()) {
                    const qsizetype space = data.indexOf(' ', pos);
                    if (space < 0)
                        break;
                    const qsizetype length = data.mid(pos, space - pos).toLongLong();
                    if (length <= space - pos + 1 || pos + length > data.size())
                        break;
                    const QByteArray record = data.mid(space + 1, pos + length - space - 2);
                    const qsizetype eq = record.indexOf('=');
                    const QByteArray key = record.left(eq);
                    const QByteArray value = record.mid(eq + 1);
                    if (key == "path")
                        paxPath = value;
                    else if (key == "linkpath")
                        paxLink = value;
                    else if (key == "size")
                        paxSize = value.toLongLong();
                    else if (key == "mtime")
                        paxMtime = static_cast<qint64>(value.toDouble());
                    pos += length;
                }
            }
            continue;
        }

        QByteArray name = tarString(h, 100);
        if (std::memcmp(h + 257, "ustar", 5) == 0) {
            const QByteArray prefix = tarString(h + 345, 155);
            if (!prefix.isEmpty())
                name = prefix + '/' + name;
        }
        QByteArray link = tarString(h + 157, 100);
        if (!longName.isEmpty())
            name = longName;
        if (!longLink.isEmpty())
            link = longLink;
        if (!paxPath.isEmpty())
            name = paxPath;
        if (!paxLink.isEmpty())
            link = paxLink;
        if (paxSize >= 0)
            size = paxSize;

        Archive::Entry e;
        e.mode = static_cast<uint>(tarNumber(h + 100, 8)) & 0777U;
        e.mtime = paxMtime >= 0 ? paxMtime : tarNumber(h + 136, 12);
        e.isDir = type == '5' || name.endsWith('/');
        e.isSymLink = type == '2';
        const bool hardLink = type == '1';
        while (name.endsWith('/'))
            name.chop(1);
        e.path = QString::fromUtf8(name);
        e.linkTarget = QString::fromUtf8(link);
        const bool isFile = type == '0' || type == '\0' || type == '7';
        e.size = isFile && !e.isDir ? size : 0;
        const qint64 content = isFile ? size : 0;
        const qint64 contentPadded = (content + kTarBlock - 1) / kTarBlock * kTarBlock;
        longName.clear();
        longLink.clear();
        paxPath.clear();
        paxLink.clear();
        paxSize = -1;
        paxMtime = -1;

        qint64 left = content;
        const ContentReader reader = [&](char *data, qint64 max) -> qint64 {
            const qint64 n = std::min(max, left);
            if (n <= 0)
                return 0;
            const qint64 got = in.read(data, n);
            if (got > 0)
                left -= got;
            return got == 0 ? -1 : got;
        };
        if (isFile || e.isDir || e.isSymLink || hardLink) {
            if (hardLink) { // stored as a link to an earlier entry: a symbolic link beside it does the same
                e.isSymLink = true;
                const qsizetype depth = e.path.count(QLatin1Char('/'));
                QString up;
                for (qsizetype i = 0; i < depth; ++i)
                    up += QLatin1String("../");
                e.linkTarget = up + e.linkTarget;
            }
            if (!e.path.isEmpty() && e.path != QLatin1String(".") && !handler(e, reader))
                return false;
        }
        if (!in.skip(left + contentPadded - content)) {
            *error = in.error.isEmpty() ? tr("The archive ends in the middle of an entry.") : in.error;
            return false;
        }
    }
}

// ---- Writing to disk -----------------------------------------------------------------------------------------------

class Extractor {
public:
    Extractor(const QString &targetDir, QStringList *created, QString *error,
              const std::function<void(const QString &)> &progress)
        : m_target(QDir::cleanPath(QDir(targetDir).absolutePath())), m_created(created), m_error(error),
          m_progress(progress) {}

    bool begin() {
        if (!QDir().mkpath(m_target)) {
            *m_error = tr("Cannot create the directory ") + m_target;
            return false;
        }
        return true;
    }

    // The absolute path of an entry, empty when the entry must not be written.
    QString resolve(const Archive::Entry &e) {
        const QString clean = QDir::cleanPath(e.path);
        if (clean.isEmpty() || QDir::isAbsolutePath(clean) || clean == QLatin1String("..") ||
            clean.startsWith(QLatin1String("../")) || clean.contains(QLatin1Char('\\'))) {
            *m_error = tr("The archive has an entry outside the target directory: ") + e.path;
            return QString();
        }
        // An entry below a symbolic link that this archive made would be written wherever the link points.
        qsizetype slash = clean.indexOf(QLatin1Char('/'));
        while (slash >= 0) {
            if (m_links.contains(clean.left(slash))) {
                *m_error = tr("The archive has an entry behind a symbolic link: ") + e.path;
                return QString();
            }
            slash = clean.indexOf(QLatin1Char('/'), slash + 1);
        }
        return m_target + QLatin1Char('/') + clean;
    }

    bool write(const Archive::Entry &e, const ContentReader &read) {
        const QString path = resolve(e);
        if (path.isEmpty())
            return false;
        if (m_progress)
            m_progress(path);
        const QFileInfo info(path);
        if (e.isDir) {
            if (info.isDir() && !info.isSymLink())
                return true;
            if (!makeParents(path) || !QDir().mkdir(path)) {
                *m_error = tr("Cannot create the directory ") + path;
                return false;
            }
            QFile::setPermissions(path, permissionsOf(e.mode | 0700U));
            note(path);
            return true;
        }
        if (!makeParents(path))
            return false;
        if ((info.exists() || info.isSymLink()) && !QFile::remove(path)) {
            *m_error = tr("Cannot replace ") + path;
            return false;
        }
        if (e.isSymLink) {
            if (!QFile::link(e.linkTarget, path)) {
                *m_error = tr("Cannot create the link ") + path;
                return false;
            }
            m_links.insert(QDir::cleanPath(e.path));
            note(path);
            return true;
        }
        QFile file(path);
        if (!file.open(QIODevice::WriteOnly)) {
            *m_error = tr("Cannot write ") + path + QLatin1String(": ") + file.errorString();
            return false;
        }
        note(path);
        QByteArray buffer(kChunk, Qt::Uninitialized);
        qint64 left = e.size;
        while (left > 0) {
            const qint64 got = read(buffer.data(), std::min(left, kChunk));
            if (got <= 0) {
                if (m_error->isEmpty())
                    *m_error = tr("The archive ends in the middle of ") + e.path;
                return false;
            }
            if (file.write(buffer.constData(), got) != got) {
                *m_error = tr("Cannot write ") + path + QLatin1String(": ") + file.errorString();
                return false;
            }
            left -= got;
        }
        file.close();
        QFile::setPermissions(path, permissionsOf(e.mode | 0600U));
        if (e.mtime > 0) {
            QFile again(path);
            if (again.open(QIODevice::ReadWrite))
                again.setFileTime(QDateTime::fromSecsSinceEpoch(e.mtime), QFile::FileModificationTime);
        }
        return true;
    }

private:
    bool makeParents(const QString &path) {
        const QString parent = QFileInfo(path).absolutePath();
        if (QFileInfo(parent).isDir())
            return true;
        // note each directory that is made, outermost first
        QStringList missing;
        QString dir = parent;
        while (dir.size() > m_target.size() && !QFileInfo::exists(dir)) {
            missing.prepend(dir);
            dir = QFileInfo(dir).absolutePath();
        }
        for (const QString &d : missing) {
            if (!QDir().mkdir(d)) {
                *m_error = tr("Cannot create the directory ") + d;
                return false;
            }
            note(d);
        }
        return true;
    }
    void note(const QString &path) {
        if (m_created != nullptr)
            m_created->append(path);
    }

    QString m_target;
    QStringList *m_created;
    QString *m_error;
    std::function<void(const QString &)> m_progress;
    QSet<QString> m_links;
};

// ---- Zip -----------------------------------------------------------------------------------------------------------

#ifdef NT_HAVE_ZLIB
quint16 le16(const char *p) {
    const auto *u = reinterpret_cast<const uchar *>(p);
    return static_cast<quint16>(u[0] | (u[1] << 8));
}
quint32 le32(const char *p) {
    const auto *u = reinterpret_cast<const uchar *>(p);
    return quint32(u[0]) | (quint32(u[1]) << 8) | (quint32(u[2]) << 16) | (quint32(u[3]) << 24);
}
quint64 le64(const char *p) { return quint64(le32(p)) | (quint64(le32(p + 4)) << 32); }

void put16(QByteArray &b, quint32 v) {
    b += static_cast<char>(v & 0xFFU);
    b += static_cast<char>((v >> 8) & 0xFFU);
}
void put32(QByteArray &b, quint32 v) {
    put16(b, v & 0xFFFFU);
    put16(b, v >> 16);
}

struct ZipEntry {
    Archive::Entry entry;
    quint16 method = 0;
    quint32 crc = 0;
    qint64 compressedSize = 0;
    qint64 headerOffset = 0;
};

QByteArray readAt(const Archive::Source &source, qint64 offset, qint64 size) {
    if (offset < 0 || size < 0 || !source.device->seek(source.offset + offset))
        return QByteArray();
    QByteArray data = source.device->read(size);
    return data.size() == size ? data : QByteArray();
}

bool readZipDirectory(Archive::Source source, QList<ZipEntry> *entries, QString *error) {
    if (source.size < 0)
        source.size = source.device->size() - source.offset;
    const QString damaged = tr("The zip archive is damaged.");
    const qint64 tailSize = std::min<qint64>(source.size, 65535 + 22);
    const QByteArray tail = readAt(source, source.size - tailSize, tailSize);
    const qsizetype eocd = tail.lastIndexOf(QByteArray("PK\x05\x06", 4));
    if (eocd < 0 || eocd + 22 > tail.size()) {
        *error = tr("This is not a zip archive.");
        return false;
    }
    const char *e = tail.constData() + eocd;
    quint64 count = le16(e + 10);
    quint64 dirSize = le32(e + 12);
    quint64 dirOffset = le32(e + 16);
    const qint64 eocdOffset = source.size - tailSize + eocd;
    if (count == 0xFFFFU || dirSize == 0xFFFFFFFFU || dirOffset == 0xFFFFFFFFU) { // zip64
        const QByteArray locator = readAt(source, eocdOffset - 20, 20);
        if (locator.size() != 20 || le32(locator.constData()) != 0x07064b50U) {
            *error = damaged;
            return false;
        }
        const QByteArray record = readAt(source, static_cast<qint64>(le64(locator.constData() + 8)), 56);
        if (record.size() != 56 || le32(record.constData()) != 0x06064b50U) {
            *error = damaged;
            return false;
        }
        count = le64(record.constData() + 32);
        dirSize = le64(record.constData() + 40);
        dirOffset = le64(record.constData() + 48);
    }
    if (dirSize > static_cast<quint64>(source.size) || dirOffset > static_cast<quint64>(source.size)) {
        *error = damaged;
        return false;
    }
    const QByteArray dir = readAt(source, static_cast<qint64>(dirOffset), static_cast<qint64>(dirSize));
    if (dir.size() != static_cast<qsizetype>(dirSize)) {
        *error = damaged;
        return false;
    }
    qsizetype pos = 0;
    for (quint64 i = 0; i < count; ++i) {
        if (pos + 46 > dir.size() || le32(dir.constData() + pos) != 0x02014b50U) {
            *error = damaged;
            return false;
        }
        const char *c = dir.constData() + pos;
        const uint madeBy = le16(c + 4);
        const uint flags = le16(c + 8);
        const qsizetype nameLength = le16(c + 28);
        const qsizetype extraLength = le16(c + 30);
        const qsizetype commentLength = le16(c + 32);
        if (pos + 46 + nameLength + extraLength + commentLength > dir.size()) {
            *error = damaged;
            return false;
        }
        if ((flags & 1U) != 0) {
            *error = tr("The zip archive is encrypted.");
            return false;
        }
        ZipEntry z;
        z.method = le16(c + 10);
        z.crc = le32(c + 16);
        quint64 compressed = le32(c + 20);
        quint64 size = le32(c + 24);
        quint64 offset = le32(c + 42);
        const quint32 external = le32(c + 38);
        QByteArray name(c + 46, nameLength);

        // modification time: the DOS fields, replaced by the "UT" extra field when it is there
        const uint dosTime = le16(c + 12);
        const uint dosDate = le16(c + 14);
        const QDateTime local(QDate(static_cast<int>(1980 + (dosDate >> 9)), static_cast<int>((dosDate >> 5) & 15U),
                                    static_cast<int>(dosDate & 31U)),
                              QTime(static_cast<int>(dosTime >> 11), static_cast<int>((dosTime >> 5) & 63U),
                                    static_cast<int>((dosTime & 31U) * 2)));
        z.entry.mtime = local.isValid() ? local.toSecsSinceEpoch() : 0;
        const char *x = c + 46 + nameLength;
        qsizetype xpos = 0;
        while (xpos + 4 <= extraLength) {
            const uint id = le16(x + xpos);
            const qsizetype length = le16(x + xpos + 2);
            const char *field = x + xpos + 4;
            if (xpos + 4 + length > extraLength)
                break;
            if (id == 0x0001U) { // zip64: the fields that are all ones, in this order
                qsizetype f = 0;
                if (size == 0xFFFFFFFFU && f + 8 <= length) {
                    size = le64(field + f);
                    f += 8;
                }
                if (compressed == 0xFFFFFFFFU && f + 8 <= length) {
                    compressed = le64(field + f);
                    f += 8;
                }
                if (offset == 0xFFFFFFFFU && f + 8 <= length)
                    offset = le64(field + f);
            } else if (id == 0x5455U && length >= 5 && (static_cast<uchar>(field[0]) & 1U) != 0) {
                z.entry.mtime = static_cast<qint32>(le32(field + 1));
            }
            xpos += 4 + length;
        }

        z.compressedSize = static_cast<qint64>(compressed);
        z.headerOffset = static_cast<qint64>(offset);
        z.entry.size = static_cast<qint64>(size);
        const bool unixAttributes = (madeBy >> 8) == 3;
        const uint unixMode = unixAttributes ? external >> 16 : 0;
        z.entry.isDir = name.endsWith('/') || (unixMode & 0170000U) == 0040000U;
        z.entry.isSymLink = (unixMode & 0170000U) == 0120000U;
        z.entry.mode = unixMode != 0 ? unixMode & 0777U : (z.entry.isDir ? 0755U : 0644U);
        while (name.endsWith('/'))
            name.chop(1);
        z.entry.path = QString::fromUtf8(name);
        if (z.entry.isDir)
            z.entry.size = 0;
        if (z.method != 0 && z.method != 8) {
            *error = tr("The zip archive uses a compression method that is not supported.");
            return false;
        }
        if (!z.entry.path.isEmpty())
            entries->append(z);
        pos += 46 + nameLength + extraLength + commentLength;
    }
    return true;
}

// Reads the content of one zip entry and checks its CRC at the end.
class ZipContent {
public:
    ZipContent(const Archive::Source &source, const ZipEntry &z) : m_entry(z) {
        const QByteArray local = readAt(source, z.headerOffset, 30);
        if (local.size() != 30 || le32(local.constData()) != 0x04034b50U)
            return;
        Archive::Source data = source;
        data.offset += z.headerOffset + 30 + le16(local.constData() + 26) + le16(local.constData() + 28);
        data.size = z.compressedSize;
        m_raw = std::make_unique<RawIn>(data);
        if (z.method == 8)
            m_inflater = std::make_unique<Inflater>(-15);
    }
    bool isValid() const { return m_raw != nullptr; }

    qint64 read(char *data, qint64 max) {
        const qint64 got = m_inflater ? m_inflater->read(data, max, *m_raw, &error) : m_raw->read(data, max);
        if (got < 0 && error.isEmpty())
            error = m_raw->error;
        if (got > 0) {
            m_crc = crc32(m_crc, reinterpret_cast<const Bytef *>(data), static_cast<uInt>(got));
            m_read += got;
            if (m_read == m_entry.entry.size && static_cast<quint32>(m_crc) != m_entry.crc) {
                error = tr("The zip archive is damaged: wrong checksum of ") + m_entry.entry.path;
                return -1;
            }
        }
        return got == 0 ? -1 : got;
    }

    QString error;

private:
    ZipEntry m_entry;
    std::unique_ptr<RawIn> m_raw;
    std::unique_ptr<Inflater> m_inflater;
    uLong m_crc = 0;
    qint64 m_read = 0;
};

// Counts what goes through to the device, for the sizes of a zip entry.
class CountingOut : public Out {
public:
    explicit CountingOut(QIODevice *device) : m_device(device) {}
    bool write(const char *data, qint64 n) override {
        if (m_device->write(data, n) != n) {
            error = tr("Cannot write the archive: ") + m_device->errorString();
            return false;
        }
        count += n;
        return true;
    }
    bool finish() override { return true; }
    qint64 count = 0;

private:
    QIODevice *m_device;
};

bool writeZip(QIODevice *device, const QList<InputEntry> &entries, int level, QString *error) {
    const QString tooLarge = tr("The zip archive would need the zip64 format, which is not written: use a tar format.");
    if (entries.size() > 65534) {
        *error = tooLarge;
        return false;
    }
    QByteArray directory;
    QByteArray buffer(kChunk, Qt::Uninitialized);
    for (const InputEntry &input : entries) {
        const Archive::Entry &e = input.entry;
        QByteArray name = e.path.toUtf8();
        if (e.isDir)
            name += '/';
        const qint64 headerOffset = device->pos();
        if (e.size > 0xFFFFFFFELL || headerOffset > 0xFFFFFFFELL) {
            *error = tooLarge;
            return false;
        }
        const QDateTime local = QDateTime::fromSecsSinceEpoch(e.mtime);
        const int year = std::max(local.date().year(), 1980);
        const auto dosDate =
            static_cast<quint32>(((year - 1980) << 9) | (local.date().month() << 5) | local.date().day());
        const auto dosTime = static_cast<quint32>((local.time().hour() << 11) | (local.time().minute() << 5) |
                                                  (local.time().second() / 2));
        const bool stored = e.isDir || e.isSymLink || e.size == 0;
        const quint32 method = stored ? 0 : 8;
        QByteArray extra;
        put16(extra, 0x5455);
        put16(extra, 5);
        extra += '\x01';
        put32(extra, static_cast<quint32>(e.mtime));

        // The sizes and the checksum are known after the data: the header is written twice.
        quint32 crc = 0;
        qint64 compressedSize = 0;
        qint64 size = 0;
        const auto localHeader = [&] {
            QByteArray h;
            put32(h, 0x04034b50);
            put16(h, 20);
            put16(h, 0x0800); // UTF-8 names
            put16(h, method);
            put16(h, dosTime);
            put16(h, dosDate);
            put32(h, crc);
            put32(h, static_cast<quint32>(compressedSize));
            put32(h, static_cast<quint32>(size));
            put16(h, static_cast<quint32>(name.size()));
            put16(h, static_cast<quint32>(extra.size()));
            return h + name + extra;
        };
        CountingOut out(device);
        if (!out.write(localHeader().constData(), localHeader().size())) {
            *error = out.error;
            return false;
        }
        out.count = 0;
        if (e.isSymLink) {
            const QByteArray target = e.linkTarget.toUtf8();
            crc = static_cast<quint32>(
                crc32(0, reinterpret_cast<const Bytef *>(target.constData()), static_cast<uInt>(target.size())));
            size = target.size();
            if (!out.write(target.constData(), target.size())) {
                *error = out.error;
                return false;
            }
        } else if (!e.isDir && e.size > 0) {
            QFile file(input.filePath);
            if (!file.open(QIODevice::ReadOnly)) {
                *error = tr("Cannot read ") + input.filePath + QLatin1String(": ") + file.errorString();
                return false;
            }
            Deflater deflater(level, -15);
            uLong sum = 0;
            for (;;) {
                const qint64 got = file.read(buffer.data(), kChunk);
                if (got < 0) {
                    *error = tr("Cannot read ") + input.filePath + QLatin1String(": ") + file.errorString();
                    return false;
                }
                sum = crc32(sum, reinterpret_cast<const Bytef *>(buffer.constData()), static_cast<uInt>(got));
                size += got;
                if (!deflater.run(buffer.constData(), got, got == 0, out)) {
                    *error = out.error.isEmpty() ? tr("Cannot compress with zlib.") : out.error;
                    return false;
                }
                if (got == 0)
                    break;
            }
            crc = static_cast<quint32>(sum);
        }
        compressedSize = out.count;
        const qint64 end = device->pos();
        if (size > 0xFFFFFFFELL || compressedSize > 0xFFFFFFFELL) {
            *error = tooLarge;
            return false;
        }
        if (!device->seek(headerOffset) || device->write(localHeader()) != localHeader().size() || !device->seek(end)) {
            *error = tr("Cannot write the archive: ") + device->errorString();
            return false;
        }

        const quint32 type = e.isSymLink ? 0120000U : e.isDir ? 0040000U : 0100000U;
        put32(directory, 0x02014b50);
        put16(directory, (3U << 8) | 20U); // made on Unix
        put16(directory, 20);
        put16(directory, 0x0800);
        put16(directory, method);
        put16(directory, dosTime);
        put16(directory, dosDate);
        put32(directory, crc);
        put32(directory, static_cast<quint32>(compressedSize));
        put32(directory, static_cast<quint32>(size));
        put16(directory, static_cast<quint32>(name.size()));
        put16(directory, static_cast<quint32>(extra.size()));
        put16(directory, 0);
        put16(directory, 0);
        put16(directory, 0);
        put32(directory, ((type | e.mode) << 16) | (e.isDir ? 0x10U : 0U));
        put32(directory, static_cast<quint32>(headerOffset));
        directory += name + extra;
    }
    const qint64 directoryOffset = device->pos();
    if (directoryOffset > 0xFFFFFFFELL) {
        *error = tooLarge;
        return false;
    }
    QByteArray end;
    put32(end, 0x06054b50);
    put16(end, 0);
    put16(end, 0);
    put16(end, static_cast<quint32>(entries.size()));
    put16(end, static_cast<quint32>(entries.size()));
    put32(end, static_cast<quint32>(directory.size()));
    put32(end, static_cast<quint32>(directoryOffset));
    put16(end, 0);
    if (device->write(directory) != directory.size() || device->write(end) != end.size()) {
        *error = tr("Cannot write the archive: ") + device->errorString();
        return false;
    }
    return true;
}
#endif // NT_HAVE_ZLIB

bool unsupported(Archive::Format format, QString *error) {
    if (format == Archive::SevenZip)
        *error = tr("7z archives are not supported; use tar.xz, tar.gz or zip.");
    else if (format == Archive::Unknown)
        *error = tr("The format of the archive is not known.");
    else
        *error = tr("This build of Nt does not have the library for ") + Archive::suffix(format) + tr(" archives.");
    return false;
}

} // namespace

Archive::Format Archive::formatFromString(const QString &name) {
    const QString n = name.toLower();
    if (n == QLatin1String("tar"))
        return Tar;
    if (n == QLatin1String("tar.gz") || n == QLatin1String("tgz"))
        return TarGz;
    if (n == QLatin1String("tar.xz") || n == QLatin1String("txz"))
        return TarXz;
    if (n == QLatin1String("tar.zst") || n == QLatin1String("tzst"))
        return TarZst;
    if (n == QLatin1String("zip"))
        return Zip;
    if (n == QLatin1String("7z"))
        return SevenZip;
    return Unknown;
}

Archive::Format Archive::formatFromFileName(const QString &name) {
    const QString n = name.toLower();
    for (const char *suffix : {"tar.gz", "tgz", "tar.xz", "txz", "tar.zst", "tzst", "tar", "zip", "7z"}) {
        if (n.endsWith(QStringLiteral(".") + QLatin1String(suffix)))
            return formatFromString(QLatin1String(suffix));
    }
    return Unknown;
}

Archive::Format Archive::detect(const Source &source) {
    RawIn in(source);
    char head[512] = {};
    qint64 got = 0;
    while (got < static_cast<qint64>(sizeof head)) {
        const qint64 n = in.read(head + got, static_cast<qint64>(sizeof head) - got);
        if (n <= 0)
            break;
        got += n;
    }
    const auto starts = [&](const char *magic, qint64 n) {
        return got >= n && std::memcmp(head, magic, static_cast<size_t>(n)) == 0;
    };
    if (starts("\x1f\x8b", 2))
        return TarGz;
    static const char xz[6] = {'\xfd', '7', 'z', 'X', 'Z', '\0'};
    if (starts(xz, 6))
        return TarXz;
    if (starts("\x28\xb5\x2f\xfd", 4))
        return TarZst;
    if (starts("PK\x03\x04", 4) || starts("PK\x05\x06", 4))
        return Zip;
    if (starts("7z\xbc\xaf\x27\x1c", 6))
        return SevenZip;
    if (got == static_cast<qint64>(sizeof head) && std::memcmp(head + 257, "ustar", 5) == 0)
        return Tar;
    return Unknown;
}

QString Archive::suffix(Format format) {
    switch (format) {
    case Tar:
        return QStringLiteral("tar");
    case TarGz:
        return QStringLiteral("tar.gz");
    case TarXz:
        return QStringLiteral("tar.xz");
    case TarZst:
        return QStringLiteral("tar.zst");
    case Zip:
        return QStringLiteral("zip");
    case SevenZip:
        return QStringLiteral("7z");
    case Unknown:
        break;
    }
    return QString();
}

bool Archive::isSupported(Format format) {
    bool supported = format == Tar;
#ifdef NT_HAVE_ZLIB
    supported = supported || format == TarGz || format == Zip;
#endif
#ifdef NT_HAVE_LZMA
    supported = supported || format == TarXz;
#endif
#ifdef NT_HAVE_ZSTD
    supported = supported || format == TarZst;
#endif
    return supported;
}

Archive::Format Archive::defaultFormat() {
    for (Format f : {TarXz, TarGz}) {
        if (isSupported(f))
            return f;
    }
    return Tar;
}

QStringList Archive::supportedFormats() {
    QStringList names;
    for (Format f : {Tar, TarGz, TarXz, TarZst, Zip}) {
        if (isSupported(f))
            names.append(suffix(f));
    }
    return names;
}

bool Archive::create(const QString &archivePath, const QStringList &sources, Format format, int level, QString *error) {
    QString dummy;
    if (error == nullptr)
        error = &dummy;
    if (!isSupported(format))
        return unsupported(format, error);
    QList<InputEntry> entries;
    if (!collectSources(sources, &entries, error))
        return false;
    QFile file(archivePath);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        *error = tr("Cannot write ") + archivePath + QLatin1String(": ") + file.errorString();
        return false;
    }
    bool ok = false;
    if (format == Zip) {
#ifdef NT_HAVE_ZLIB
        ok = writeZip(&file, entries, level, error);
#endif
    } else {
        RawOut raw(&file);
        const std::unique_ptr<Out> packed = openOut(&raw, format, level);
        Out &out = packed ? *packed : static_cast<Out &>(raw);
        ok = writeTar(out, entries, error);
        if (ok && !out.finish()) {
            *error = out.error;
            ok = false;
        }
    }
    file.close();
    if (!ok)
        QFile::remove(archivePath);
    return ok;
}

bool Archive::list(const Source &source, QList<Entry> *entries, QString *error) {
    QString dummy;
    if (error == nullptr)
        error = &dummy;
    const Format format = detect(source);
    if (!isSupported(format))
        return unsupported(format, error);
    if (format == Zip) {
#ifdef NT_HAVE_ZLIB
        QList<ZipEntry> zip;
        if (!readZipDirectory(source, &zip, error))
            return false;
        for (const ZipEntry &z : std::as_const(zip)) {
            Entry e = z.entry;
            if (e.isSymLink && e.size <= 4096) { // the target of the link is the content
                ZipContent content(source, z);
                QByteArray target(e.size, Qt::Uninitialized);
                qint64 got = 0;
                while (content.isValid() && got < e.size) {
                    const qint64 n = content.read(target.data() + got, e.size - got);
                    if (n <= 0)
                        break;
                    got += n;
                }
                if (got == e.size)
                    e.linkTarget = QString::fromUtf8(target);
                e.size = 0;
            }
            entries->append(e);
        }
#endif
        return true;
    }
    const std::unique_ptr<In> in = openIn(source, format);
    const bool ok = readTar(
        *in,
        [&](const Entry &e, const ContentReader &) {
            entries->append(e);
            return true;
        },
        error);
    if (!ok && error->isEmpty())
        *error = in->error;
    return ok;
}

bool Archive::extract(const Source &source, const QString &targetDir, QStringList *created, QString *error,
                      const std::function<void(const QString &)> &progress) {
    QString dummy;
    if (error == nullptr)
        error = &dummy;
    error->clear();
    const Format format = detect(source);
    if (!isSupported(format))
        return unsupported(format, error);
    Extractor extractor(targetDir, created, error, progress);
    if (!extractor.begin())
        return false;
    if (format == Zip) {
#ifdef NT_HAVE_ZLIB
        QList<ZipEntry> zip;
        if (!readZipDirectory(source, &zip, error))
            return false;
        for (const ZipEntry &z : std::as_const(zip)) {
            ZipContent content(source, z);
            if (!content.isValid()) {
                *error = tr("The zip archive is damaged.");
                return false;
            }
            Entry e = z.entry;
            if (e.isSymLink) { // the target of the link is the content
                if (e.size > 4096) {
                    *error = tr("The zip archive is damaged.");
                    return false;
                }
                QByteArray target(e.size, Qt::Uninitialized);
                qint64 got = 0;
                while (got < e.size) {
                    const qint64 n = content.read(target.data() + got, e.size - got);
                    if (n <= 0) {
                        *error = content.error.isEmpty() ? tr("The zip archive is damaged.") : content.error;
                        return false;
                    }
                    got += n;
                }
                e.linkTarget = QString::fromUtf8(target);
                e.size = 0;
            }
            const bool ok = extractor.write(e, [&](char *data, qint64 max) { return content.read(data, max); });
            if (!ok) {
                if (!content.error.isEmpty())
                    *error = content.error;
                return false;
            }
        }
#endif
        return true;
    }
    const std::unique_ptr<In> in = openIn(source, format);
    const bool ok =
        readTar(*in, [&](const Entry &e, const ContentReader &read) { return extractor.write(e, read); }, error);
    if (!ok && !in->error.isEmpty())
        *error = in->error;
    return ok;
}

bool Archive::list(const QString &archivePath, QList<Entry> *entries, QString *error) {
    QFile file(archivePath);
    if (!file.open(QIODevice::ReadOnly)) {
        if (error != nullptr)
            *error = tr("Cannot read ") + archivePath + QLatin1String(": ") + file.errorString();
        return false;
    }
    return list(Source{&file, 0, -1}, entries, error);
}

bool Archive::extract(const QString &archivePath, const QString &targetDir, QStringList *created, QString *error,
                      const std::function<void(const QString &)> &progress) {
    QFile file(archivePath);
    if (!file.open(QIODevice::ReadOnly)) {
        if (error != nullptr)
            *error = tr("Cannot read ") + archivePath + QLatin1String(": ") + file.errorString();
        return false;
    }
    return extract(Source{&file, 0, -1}, targetDir, created, error, progress);
}

} // namespace QInstaller
