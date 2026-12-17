// MIT License - see LICENSE
#include "qlinuxfbintegration_p.h"

#include "platforms/fb/qfbtty_p.h"
#include "platforms/kms/qkmsdevice_p.h"

#include <QtCore/qdebug.h>
#include <QtCore/qstringlist.h>

#include <cerrno>
#include <cstring>

#include <fcntl.h>
#include <linux/fb.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

namespace {

// The value of `key` in options such as "fb=/dev/fb1:size=800x480", or a null string if it is not there; an option
// without a value gives an empty, not null, string.
QString option(const QString &options, const char *key) {
    const QString name = QString::fromLatin1(key);
    for (const QString &item : options.split(QChar(':'), Qt::SkipEmptyParts)) {
        if (item == name)
            return QString::fromLatin1("");
        if (item.startsWith(name + QChar('=')))
            return item.mid(name.size() + 1);
    }
    return QString();
}

// Reads "800x480" (or the pair of an offset, "10x20").
bool parsePair(const QString &text, int *a, int *b) {
    const qsizetype x = text.indexOf(QChar('x'));
    if (x < 0)
        return false;
    bool okA = false, okB = false;
    *a = text.left(x).toInt(&okA);
    *b = text.mid(x + 1).toInt(&okB);
    return okA && okB;
}

std::uint32_t scale(std::uint32_t value8, int length) {
    if (length >= 8)
        return value8 << (length - 8);
    return value8 >> (8 - length);
}

} // namespace

void qFbConvert(const QImage &frame, const QRect &rect, unsigned char *pixels, int stride,
                const QFbPixelLayout &layout) {
    const QRect r = rect.intersected(frame.rect());
    if (r.isEmpty())
        return;
    const int bytes = layout.bitsPerPixel / 8;
    const bool direct32 = layout.bitsPerPixel == 32 && layout.red.offset == 16 && layout.red.length == 8 &&
                          layout.green.offset == 8 && layout.green.length == 8 && layout.blue.offset == 0 &&
                          layout.blue.length == 8;
    for (int y = r.top(); y <= r.bottom(); ++y) {
        const auto *source = reinterpret_cast<const QRgb *>( // NOLINT(cppcoreguidelines-pro-type-reinterpret-cast)
            frame.constScanLine(y));
        unsigned char *line = pixels + static_cast<std::ptrdiff_t>(y) * stride;
        if (direct32) {
            // The frame's own format, as the most common framebuffers have it.
            std::memcpy(line + r.left() * 4, source + r.left(), static_cast<std::size_t>(r.width()) * 4);
            continue;
        }
        for (int x = r.left(); x <= r.right(); ++x) {
            const QRgb p = source[x];
            std::uint32_t value = (scale(static_cast<std::uint32_t>(qRed(p)), layout.red.length) << layout.red.offset) |
                                  (scale(static_cast<std::uint32_t>(qGreen(p)), layout.green.length)
                                   << layout.green.offset) |
                                  (scale(static_cast<std::uint32_t>(qBlue(p)), layout.blue.length)
                                   << layout.blue.offset);
            if (layout.alpha.length > 0)
                value |= ((1U << layout.alpha.length) - 1U) << layout.alpha.offset;
            unsigned char *out = line + static_cast<std::ptrdiff_t>(x) * bytes;
            for (int i = 0; i < bytes; ++i) // little-endian, as the framebuffers of Linux are
                out[i] = static_cast<unsigned char>(value >> (8 * i));
        }
    }
}

QLinuxFbIntegration *QLinuxFbIntegration::create(const QString &options) {
    std::unique_ptr<QLinuxFbIntegration> integration(new QLinuxFbIntegration);
    QString error;
    const bool drm = envFlag("QT_QPA_FB_DRM");
    const bool ok = drm ? integration->openDrm(options, &error) : integration->openFramebuffer(options, &error);
    if (!ok) {
        qWarning("linuxfb: %s", qPrintable(error));
        return nullptr;
    }
    return integration.release();
}

bool QLinuxFbIntegration::openFramebuffer(const QString &options, QString *error) {
    QString path = option(options, "fb");
    if (path.isEmpty())
        path = QStringLiteral("/dev/fb0");
    const QByteArray native = path.toLocal8Bit();
    m_fd = ::open(native.constData(), O_RDWR | O_CLOEXEC);
    if (m_fd < 0) {
        *error = QStringLiteral("cannot open %1: %2").arg(path, QString::fromLocal8Bit(std::strerror(errno)));
        return false;
    }

    int width = 0, height = 0;
    QSizeF physical;
    std::size_t start = 0;
    struct stat info{};
    fstat(m_fd, &info);
    const bool file = S_ISREG(info.st_mode);
    if (file) {
        int depth = 32;
        const QString depthText = option(options, "depth");
        if (!depthText.isEmpty())
            depth = depthText.toInt();
        if (!parsePair(option(options, "size"), &width, &height) || width <= 0 || height <= 0 ||
            (depth != 16 && depth != 24 && depth != 32)) {
            *error = QStringLiteral("%1 is a file: give its size= and a depth= of 16, 24 or 32").arg(path);
            return false;
        }
        m_layout.bitsPerPixel = depth;
        if (depth == 16)
            m_layout = QFbPixelLayout{16, {11, 5}, {5, 6}, {0, 5}, {0, 0}};
        m_stride = width * depth / 8;
        m_mapSize = static_cast<std::size_t>(m_stride) * static_cast<std::size_t>(height);
        if (static_cast<std::size_t>(info.st_size) < m_mapSize && ftruncate(m_fd, static_cast<off_t>(m_mapSize)) != 0) {
            *error = QStringLiteral("cannot size %1").arg(path);
            return false;
        }
    } else {
        fb_var_screeninfo var{};
        fb_fix_screeninfo fix{};
        if (ioctl(m_fd, FBIOGET_FSCREENINFO, &fix) != 0 || ioctl(m_fd, FBIOGET_VSCREENINFO, &var) != 0) {
            *error = QStringLiteral("%1 is not a framebuffer device").arg(path);
            return false;
        }
        if (fix.visual != FB_VISUAL_TRUECOLOR && fix.visual != FB_VISUAL_DIRECTCOLOR) {
            *error = QStringLiteral("%1 has a palette, which Nt does not draw with").arg(path);
            return false;
        }
        if (var.bits_per_pixel != 16 && var.bits_per_pixel != 24 && var.bits_per_pixel != 32) {
            *error = QStringLiteral("%1 has %2 bits a pixel; Nt draws with 16, 24 or 32").arg(path).arg(var.bits_per_pixel);
            return false;
        }
        width = static_cast<int>(var.xres);
        height = static_cast<int>(var.yres);
        m_layout.bitsPerPixel = static_cast<int>(var.bits_per_pixel);
        m_layout.red = {static_cast<int>(var.red.offset), static_cast<int>(var.red.length)};
        m_layout.green = {static_cast<int>(var.green.offset), static_cast<int>(var.green.length)};
        m_layout.blue = {static_cast<int>(var.blue.offset), static_cast<int>(var.blue.length)};
        m_layout.alpha = {static_cast<int>(var.transp.offset), static_cast<int>(var.transp.length)};
        m_stride = static_cast<int>(fix.line_length);
        m_mapSize = fix.smem_len;
        // The visible part when the device pans.
        start = static_cast<std::size_t>(var.yoffset) * fix.line_length + var.xoffset * var.bits_per_pixel / 8;
        if (var.width > 0 && var.height > 0 && var.width != 0xffffffffU && var.height != 0xffffffffU)
            physical = QSizeF(var.width, var.height);
    }

    int sizeW = 0, sizeH = 0;
    if (!file && parsePair(option(options, "size"), &sizeW, &sizeH) && sizeW > 0 && sizeH > 0) {
        width = sizeW;
        height = sizeH;
    }
    int offsetX = 0, offsetY = 0;
    if (parsePair(option(options, "offset"), &offsetX, &offsetY) && offsetX >= 0 && offsetY >= 0)
        start += static_cast<std::size_t>(offsetY) * static_cast<std::size_t>(m_stride) +
                 static_cast<std::size_t>(offsetX * m_layout.bitsPerPixel / 8);
    int mmW = 0, mmH = 0;
    if (parsePair(option(options, "mmsize"), &mmW, &mmH) && mmW > 0 && mmH > 0)
        physical = QSizeF(mmW, mmH);
    // The screen has to fit in the memory of the device.
    const std::size_t needed = start + static_cast<std::size_t>(m_stride) * static_cast<std::size_t>(height);
    if (width <= 0 || height <= 0 || needed > m_mapSize ||
        width * m_layout.bitsPerPixel / 8 > m_stride) {
        *error = QStringLiteral("a screen of %1x%2 does not fit in %3").arg(width).arg(height).arg(path);
        return false;
    }

    void *map = mmap(nullptr, m_mapSize, PROT_READ | PROT_WRITE, MAP_SHARED, m_fd, 0);
    if (map == MAP_FAILED) {
        *error = QStringLiteral("cannot map %1: %2").arg(path, QString::fromLocal8Bit(std::strerror(errno)));
        return false;
    }
    m_map = static_cast<unsigned char *>(map);
    m_screenPixels = m_map + start;

    if (!file && option(options, "nographicsmodeswitch").isNull())
        m_tty = std::make_unique<QFbTty>(option(options, "tty"));

    const QString name = path.mid(path.lastIndexOf(QChar('/')) + 1);
    setScreen(std::make_unique<QFbScreen>(name, QRect(0, 0, width, height), m_layout.bitsPerPixel, physical));
    return true;
}

bool QLinuxFbIntegration::openDrm(const QString &options, QString *error) {
    m_kms = QtKmsPrivate::Device::open(error);
    if (!m_kms)
        return false;
    m_kmsPresenter = std::make_unique<QtKmsPrivate::DumbPresenter>(m_kms.get());
    if (!m_kmsPresenter->create()) {
        *error = QStringLiteral("%1 has no buffers for %2").arg(m_kms->path(), m_kms->outputName());
        return false;
    }
    QSizeF physical = m_kms->physicalSize();
    int mmW = 0, mmH = 0;
    if (parsePair(option(options, "mmsize"), &mmW, &mmH) && mmW > 0 && mmH > 0)
        physical = QSizeF(mmW, mmH);
    if (option(options, "nographicsmodeswitch").isNull())
        m_tty = std::make_unique<QFbTty>(option(options, "tty"));
    setScreen(std::make_unique<QFbScreen>(m_kms->outputName(), QRect(QPoint(0, 0), m_kms->size()), 32, physical));
    return true;
}

QLinuxFbIntegration::~QLinuxFbIntegration() {
    m_kmsPresenter.reset();
    m_kms.reset();
    if (m_map)
        munmap(m_map, m_mapSize);
    if (m_fd >= 0)
        ::close(m_fd);
}

void QLinuxFbIntegration::present(const QImage &frame, const QRegion &region) {
    if (m_kmsPresenter) {
        m_kmsPresenter->present(frame, region);
        return;
    }
    if (!m_screenPixels)
        return;
    for (const QRect &rect : region.rects())
        qFbConvert(frame, rect, m_screenPixels, m_stride, m_layout);
}
