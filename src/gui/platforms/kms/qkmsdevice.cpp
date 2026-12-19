// MIT License - see LICENSE
#include "qkmsdevice_p.h"

#include <QtCore/qdebug.h>
#include <QtCore/qfile.h>
#include <QtCore/qjsonarray.h>
#include <QtCore/qjsondocument.h>
#include <QtCore/qjsonobject.h>
#include <QtCore/qstringlist.h>
#include <QtCore/qtenvironmentvariables.h>
#include <QtGui/qimage.h>

#include <algorithm>
#include <cerrno>
#include <cstring>

#include <drm/drm.h>
#include <drm/drm_fourcc.h>
#include <drm/drm_mode.h>
#include <fcntl.h>
#include <poll.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <unistd.h>

namespace QtKmsPrivate {

namespace {

int drmIoctl(int fd, unsigned long request, void *arg) {
    int result = 0;
    do {
        result = ioctl(fd, request, arg);
    } while (result == -1 && (errno == EINTR || errno == EAGAIN));
    return result;
}

std::uint64_t pointerValue(const void *p) { return static_cast<std::uint64_t>(reinterpret_cast<std::uintptr_t>(p)); }

// A connector with its modes and encoders, read with the two calls the kernel needs: one for the counts, one for
// the arrays.
struct Connector {
    drm_mode_get_connector info{};
    std::vector<drm_mode_modeinfo> modes;
    std::vector<std::uint32_t> encoders;
};

bool readConnector(int fd, std::uint32_t id, Connector *connector) {
    for (int attempt = 0; attempt < 4; ++attempt) {
        drm_mode_get_connector counts{};
        counts.connector_id = id;
        if (drmIoctl(fd, DRM_IOCTL_MODE_GETCONNECTOR, &counts) != 0)
            return false;
        connector->modes.assign(counts.count_modes, drm_mode_modeinfo{});
        connector->encoders.assign(counts.count_encoders, 0);
        // A dummy mode stops the kernel from probing the connector again for the second call.
        drm_mode_modeinfo dummy{};
        drm_mode_get_connector full{};
        full.connector_id = id;
        full.count_modes = counts.count_modes;
        full.count_encoders = counts.count_encoders;
        full.modes_ptr = pointerValue(counts.count_modes ? connector->modes.data() : &dummy);
        full.encoders_ptr = pointerValue(connector->encoders.data());
        if (counts.count_modes == 0)
            full.count_modes = 1;
        if (drmIoctl(fd, DRM_IOCTL_MODE_GETCONNECTOR, &full) != 0)
            return false;
        if (full.count_modes <= counts.count_modes + (counts.count_modes == 0 ? 1U : 0U) &&
            full.count_encoders <= counts.count_encoders) {
            if (counts.count_modes == 0)
                connector->modes.clear();
            else
                connector->modes.resize(full.count_modes);
            connector->encoders.resize(full.count_encoders);
            connector->info = full;
            return true;
        }
        // The counts changed between the calls (a monitor was plugged in): read again.
    }
    return false;
}

struct Resources {
    std::vector<std::uint32_t> crtcs;
    std::vector<std::uint32_t> connectors;
    std::vector<std::uint32_t> encoders;
};

bool readResources(int fd, Resources *resources) {
    drm_mode_card_res counts{};
    if (drmIoctl(fd, DRM_IOCTL_MODE_GETRESOURCES, &counts) != 0)
        return false;
    resources->crtcs.assign(counts.count_crtcs, 0);
    resources->connectors.assign(counts.count_connectors, 0);
    resources->encoders.assign(counts.count_encoders, 0);
    drm_mode_card_res full{};
    full.count_crtcs = counts.count_crtcs;
    full.count_connectors = counts.count_connectors;
    full.count_encoders = counts.count_encoders;
    full.crtc_id_ptr = pointerValue(resources->crtcs.data());
    full.connector_id_ptr = pointerValue(resources->connectors.data());
    full.encoder_id_ptr = pointerValue(resources->encoders.data());
    if (drmIoctl(fd, DRM_IOCTL_MODE_GETRESOURCES, &full) != 0)
        return false;
    resources->crtcs.resize(std::min(full.count_crtcs, counts.count_crtcs));
    resources->connectors.resize(std::min(full.count_connectors, counts.count_connectors));
    resources->encoders.resize(std::min(full.count_encoders, counts.count_encoders));
    return !resources->connectors.empty() && !resources->crtcs.empty();
}

// The CRTC to drive a connector: the one its encoder uses now, or the first free one an encoder can use.
std::uint32_t crtcFor(int fd, const Connector &connector, const Resources &resources,
                      const std::vector<std::uint32_t> &taken) {
    const auto isTaken = [&taken](std::uint32_t crtc) {
        return std::find(taken.begin(), taken.end(), crtc) != taken.end();
    };
    if (connector.info.encoder_id) {
        drm_mode_get_encoder encoder{};
        encoder.encoder_id = connector.info.encoder_id;
        if (drmIoctl(fd, DRM_IOCTL_MODE_GETENCODER, &encoder) == 0 && encoder.crtc_id && !isTaken(encoder.crtc_id))
            return encoder.crtc_id;
    }
    for (std::uint32_t id : connector.encoders) {
        drm_mode_get_encoder encoder{};
        encoder.encoder_id = id;
        if (drmIoctl(fd, DRM_IOCTL_MODE_GETENCODER, &encoder) != 0)
            continue;
        for (std::size_t i = 0; i < resources.crtcs.size() && i < 32; ++i)
            if ((encoder.possible_crtcs & (1U << i)) && !isTaken(resources.crtcs[i]))
                return resources.crtcs[i];
    }
    return 0;
}

} // namespace

QString connectorName(std::uint32_t type, std::uint32_t typeId) {
    // The names Qt's eglfs_kms gives, so that a configuration written for Qt names the same outputs.
    static const char *const names[] = {"None", "VGA",     "DVI", "DVI", "DVI",       "Composite", "TV",
                                        "LVDS", "CTV",     "DIN", "DP",  "HDMI",      "HDMI",      "TV",
                                        "eDP",  "Virtual", "DSI", "DPI", "Writeback", "SPI",       "USB"};
    const char *kind = type < sizeof(names) / sizeof(names[0]) ? names[type] : "Unknown";
    return QString::fromLatin1(kind) + QString::number(typeId);
}

OutputConfig parseMode(const QString &mode) {
    OutputConfig config;
    const QString m = mode.trimmed().toLower();
    if (m.isEmpty() || m == QLatin1String("preferred"))
        return config;
    if (m == QLatin1String("current")) {
        config.mode = OutputConfig::Current;
        return config;
    }
    if (m == QLatin1String("off") || m == QLatin1String("skip")) {
        config.mode = OutputConfig::Off;
        return config;
    }
    const qsizetype at = m.indexOf(QChar('@'));
    const QString size = at < 0 ? m : m.left(at);
    const qsizetype x = size.indexOf(QChar('x'));
    bool okW = false, okH = false;
    const int w = x < 0 ? 0 : size.left(x).toInt(&okW);
    const int h = x < 0 ? 0 : size.mid(x + 1).toInt(&okH);
    if (okW && okH && w > 0 && h > 0) {
        config.mode = OutputConfig::Size;
        config.size = QSize(w, h);
        if (at >= 0)
            config.refresh = m.mid(at + 1).toInt();
    }
    return config;
}

Config parseConfig(const QByteArray &json) {
    Config config;
    const QJsonDocument document = QJsonDocument::fromJson(json);
    if (!document.isObject())
        return config;
    const QJsonObject root = document.object();
    config.device = root.value(QStringLiteral("device")).toString();
    const QJsonArray outputs = root.value(QStringLiteral("outputs")).toArray();
    for (qsizetype i = 0; i < outputs.size(); ++i) {
        const QJsonObject o = outputs.at(i).toObject();
        OutputConfig output = parseMode(o.value(QStringLiteral("mode")).toString());
        output.name = o.value(QStringLiteral("name")).toString();
        const double w = o.value(QStringLiteral("physicalWidth")).toDouble();
        const double h = o.value(QStringLiteral("physicalHeight")).toDouble();
        if (w > 0 && h > 0)
            output.physicalSize = QSizeF(w, h);
        config.outputs.push_back(output);
    }
    return config;
}

std::unique_ptr<Device> Device::open(QString *error) {
    Config config;
    const QByteArray configPath = qgetenv("QT_QPA_EGLFS_KMS_CONFIG");
    if (!configPath.isEmpty()) {
        QFile file(QString::fromLocal8Bit(configPath));
        if (file.open(QIODevice::ReadOnly))
            config = parseConfig(file.readAll());
        else
            qWarning("kms: cannot read the configuration %s", configPath.constData());
    }
    QStringList candidates;
    if (!config.device.isEmpty())
        candidates.append(config.device);
    else
        for (int i = 0; i < 8; ++i)
            candidates.append(QStringLiteral("/dev/dri/card%1").arg(i));

    QString lastError = QStringLiteral("no DRM device (/dev/dri/card*)");
    for (const QString &path : candidates) {
        const QByteArray native = path.toLocal8Bit();
        const int fd = ::open(native.constData(), O_RDWR | O_CLOEXEC);
        if (fd < 0) {
            if (errno != ENOENT)
                lastError =
                    QStringLiteral("cannot open %1: %2").arg(path, QString::fromLocal8Bit(std::strerror(errno)));
            continue;
        }
        std::unique_ptr<Device> device(new Device);
        device->m_fd = fd;
        device->m_path = path;
        QString why;
        if (device->pickOutput(config, &why)) {
            drmIoctl(fd, DRM_IOCTL_SET_MASTER, nullptr); // usually already master; fails harmlessly otherwise
            // Only the master may set modes. Authenticating the magic 0 is refused with EACCES to anyone else (as
            // libdrm's drmIsMaster() tests it): then a display server already shows this device.
            drm_auth auth{};
            if (drmIoctl(fd, DRM_IOCTL_AUTH_MAGIC, &auth) != 0 && errno == EACCES) {
                lastError = QStringLiteral("%1: another program, such as a display server, is showing it").arg(path);
                continue;
            }
            return device;
        }
        lastError = QStringLiteral("%1: %2").arg(path, why);
    }
    if (error)
        *error = lastError;
    return nullptr;
}

bool Device::pickOutput(const Config &config, QString *error) {
    Resources resources;
    if (!readResources(m_fd, &resources)) {
        *error = QStringLiteral("not a display device with mode setting");
        return false;
    }
    bool indexOk = false;
    const int index = qgetenv("QT_QPA_EGLFS_KMS_CONNECTOR_INDEX").toInt(&indexOk);
    for (std::size_t i = 0; i < resources.connectors.size(); ++i) {
        if (indexOk && static_cast<int>(i) != index)
            continue;
        Connector connector;
        if (!readConnector(m_fd, resources.connectors[i], &connector))
            continue;
        if (connector.info.connection != 1 || connector.modes.empty()) // 1: DRM_MODE_CONNECTED
            continue;
        const QString name = connectorName(connector.info.connector_type, connector.info.connector_type_id);
        OutputConfig wanted;
        for (const OutputConfig &o : config.outputs)
            if (o.name.compare(name, Qt::CaseInsensitive) == 0)
                wanted = o;
        if (wanted.mode == OutputConfig::Off)
            continue;

        const std::uint32_t crtc = crtcFor(m_fd, connector, resources, {});
        if (!crtc)
            continue;
        drm_mode_crtc current{};
        current.crtc_id = crtc;
        const bool haveCurrent = drmIoctl(m_fd, DRM_IOCTL_MODE_GETCRTC, &current) == 0;

        const drm_mode_modeinfo *chosen = nullptr;
        if (wanted.mode == OutputConfig::Current && haveCurrent && current.mode_valid) {
            chosen = &current.mode;
        } else if (wanted.mode == OutputConfig::Size) {
            for (const drm_mode_modeinfo &m : connector.modes)
                if (m.hdisplay == wanted.size.width() && m.vdisplay == wanted.size.height() &&
                    (wanted.refresh == 0 || static_cast<int>(m.vrefresh) == wanted.refresh) && !chosen)
                    chosen = &m;
            if (!chosen)
                qWarning("kms: %s has no mode %dx%d; using its preferred one", qPrintable(name), wanted.size.width(),
                         wanted.size.height());
        }
        if (!chosen)
            for (const drm_mode_modeinfo &m : connector.modes)
                if ((m.type & DRM_MODE_TYPE_PREFERRED) && !chosen)
                    chosen = &m;
        if (!chosen)
            chosen = &connector.modes.front();

        m_mode.resize(sizeof(drm_mode_modeinfo));
        std::memcpy(m_mode.data(), chosen, sizeof(drm_mode_modeinfo));
        if (haveCurrent) {
            m_saved.resize(sizeof(drm_mode_crtc));
            std::memcpy(m_saved.data(), &current, sizeof(drm_mode_crtc));
        }
        m_connector = connector.info.connector_id;
        m_crtc = crtc;
        m_outputName = name;
        m_refresh = chosen->vrefresh ? static_cast<int>(chosen->vrefresh) : 60;
        if (!wanted.physicalSize.isEmpty())
            m_physical = wanted.physicalSize;
        else if (connector.info.mm_width && connector.info.mm_height)
            m_physical = QSizeF(connector.info.mm_width, connector.info.mm_height);
        return true;
    }
    *error = QStringLiteral("no connected output");
    return false;
}

Device::~Device() {
    if (m_fd < 0)
        return;
    if (m_cursor.handle) {
        hideCursor();
        destroyBuffer(&m_cursor);
    }
    if (m_flipPending)
        waitForFlip();
    if (m_modeSet && !m_saved.empty()) {
        // Puts back what the console showed, so that it is not left on a frame of the application.
        drm_mode_crtc saved{};
        std::memcpy(&saved, m_saved.data(), sizeof(saved));
        std::uint32_t connector = m_connector;
        saved.set_connectors_ptr = pointerValue(&connector);
        saved.count_connectors = saved.fb_id ? 1 : 0;
        drmIoctl(m_fd, DRM_IOCTL_MODE_SETCRTC, &saved);
    }
    drmIoctl(m_fd, DRM_IOCTL_DROP_MASTER, nullptr);
    ::close(m_fd);
}

QSize Device::size() const {
    if (m_mode.size() != sizeof(drm_mode_modeinfo))
        return QSize();
    drm_mode_modeinfo mode{};
    std::memcpy(&mode, m_mode.data(), sizeof(mode));
    return QSize(mode.hdisplay, mode.vdisplay);
}

bool Device::createBuffer(Buffer *buffer) {
    const QSize s = size();
    drm_mode_create_dumb create{};
    create.width = static_cast<std::uint32_t>(s.width());
    create.height = static_cast<std::uint32_t>(s.height());
    create.bpp = 32;
    if (drmIoctl(m_fd, DRM_IOCTL_MODE_CREATE_DUMB, &create) != 0)
        return false;
    buffer->handle = create.handle;
    buffer->pitch = create.pitch;
    buffer->size = create.size;
    buffer->width = s.width();
    buffer->height = s.height();
    buffer->framebuffer = addFramebuffer(create.handle, s.width(), s.height(), create.pitch, DRM_FORMAT_XRGB8888);
    drm_mode_map_dumb map{};
    map.handle = create.handle;
    void *pixels = MAP_FAILED;
    if (buffer->framebuffer && drmIoctl(m_fd, DRM_IOCTL_MODE_MAP_DUMB, &map) == 0)
        pixels = mmap(nullptr, static_cast<std::size_t>(create.size), PROT_READ | PROT_WRITE, MAP_SHARED, m_fd,
                      static_cast<off_t>(map.offset));
    if (pixels == MAP_FAILED) {
        destroyBuffer(buffer);
        return false;
    }
    buffer->pixels = static_cast<unsigned char *>(pixels);
    std::memset(buffer->pixels, 0, static_cast<std::size_t>(create.size));
    return true;
}

void Device::destroyBuffer(Buffer *buffer) {
    if (buffer->pixels)
        munmap(buffer->pixels, static_cast<std::size_t>(buffer->size));
    if (buffer->framebuffer)
        removeFramebuffer(buffer->framebuffer);
    if (buffer->handle) {
        drm_mode_destroy_dumb destroy{};
        destroy.handle = buffer->handle;
        drmIoctl(m_fd, DRM_IOCTL_MODE_DESTROY_DUMB, &destroy);
    }
    *buffer = Buffer{};
}

std::uint32_t Device::addFramebuffer(std::uint32_t handle, int width, int height, std::uint32_t pitch,
                                     std::uint32_t fourcc) {
    drm_mode_fb_cmd2 cmd{};
    cmd.width = static_cast<std::uint32_t>(width);
    cmd.height = static_cast<std::uint32_t>(height);
    cmd.pixel_format = fourcc;
    cmd.handles[0] = handle;
    cmd.pitches[0] = pitch;
    if (drmIoctl(m_fd, DRM_IOCTL_MODE_ADDFB2, &cmd) == 0)
        return cmd.fb_id;
    // Older drivers have only the first call, with a depth in place of a format.
    drm_mode_fb_cmd old{};
    old.width = cmd.width;
    old.height = cmd.height;
    old.pitch = pitch;
    old.bpp = 32;
    old.depth = fourcc == DRM_FORMAT_ARGB8888 ? 32 : 24;
    old.handle = handle;
    if (drmIoctl(m_fd, DRM_IOCTL_MODE_ADDFB, &old) == 0)
        return old.fb_id;
    return 0;
}

void Device::removeFramebuffer(std::uint32_t framebuffer) {
    unsigned int id = framebuffer;
    drmIoctl(m_fd, DRM_IOCTL_MODE_RMFB, &id);
}

bool Device::setCursor(const QImage &image) {
    if (!m_cursor.handle) {
        drm_mode_create_dumb create{};
        create.width = 64;
        create.height = 64;
        create.bpp = 32;
        if (drmIoctl(m_fd, DRM_IOCTL_MODE_CREATE_DUMB, &create) != 0)
            return false;
        m_cursor.handle = create.handle;
        m_cursor.pitch = create.pitch;
        m_cursor.size = create.size;
        m_cursor.width = 64;
        m_cursor.height = 64;
        drm_mode_map_dumb map{};
        map.handle = create.handle;
        void *pixels = MAP_FAILED;
        if (drmIoctl(m_fd, DRM_IOCTL_MODE_MAP_DUMB, &map) == 0)
            pixels = mmap(nullptr, static_cast<std::size_t>(create.size), PROT_READ | PROT_WRITE, MAP_SHARED, m_fd,
                          static_cast<off_t>(map.offset));
        if (pixels == MAP_FAILED) {
            destroyBuffer(&m_cursor);
            return false;
        }
        m_cursor.pixels = static_cast<unsigned char *>(pixels);
    }
    std::memset(m_cursor.pixels, 0, static_cast<std::size_t>(m_cursor.size));
    const QImage argb = image.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    for (int y = 0; y < std::min(argb.height(), 64); ++y)
        std::memcpy(m_cursor.pixels + static_cast<std::size_t>(y) * m_cursor.pitch, argb.constScanLine(y),
                    static_cast<std::size_t>(std::min(argb.width(), 64)) * 4);
    drm_mode_cursor cursor{};
    cursor.flags = DRM_MODE_CURSOR_BO;
    cursor.crtc_id = m_crtc;
    cursor.handle = m_cursor.handle;
    cursor.width = 64;
    cursor.height = 64;
    return drmIoctl(m_fd, DRM_IOCTL_MODE_CURSOR, &cursor) == 0;
}

void Device::moveCursor(int x, int y) {
    drm_mode_cursor cursor{};
    cursor.flags = DRM_MODE_CURSOR_MOVE;
    cursor.crtc_id = m_crtc;
    cursor.x = x;
    cursor.y = y;
    drmIoctl(m_fd, DRM_IOCTL_MODE_CURSOR, &cursor);
}

void Device::hideCursor() {
    drm_mode_cursor cursor{};
    cursor.flags = DRM_MODE_CURSOR_BO;
    cursor.crtc_id = m_crtc;
    drmIoctl(m_fd, DRM_IOCTL_MODE_CURSOR, &cursor);
}

void Device::waitForFlip() {
    while (m_flipPending) {
        pollfd p{m_fd, POLLIN, 0};
        if (poll(&p, 1, 1000) <= 0) {
            m_flipPending = false; // the event never came: go on rather than hang
            return;
        }
        alignas(8) char events[1024];
        const ssize_t n = ::read(m_fd, events, sizeof(events));
        if (n <= 0) {
            m_flipPending = false;
            return;
        }
        for (ssize_t at = 0; at + static_cast<ssize_t>(sizeof(drm_event)) <= n;) {
            drm_event event{};
            std::memcpy(&event, events + at, sizeof(event));
            if (event.type == DRM_EVENT_FLIP_COMPLETE)
                m_flipPending = false;
            if (event.length == 0)
                break;
            at += event.length;
        }
    }
}

bool Device::show(std::uint32_t framebuffer) {
    if (!m_modeSet) {
        drm_mode_crtc crtc{};
        std::uint32_t connector = m_connector;
        crtc.crtc_id = m_crtc;
        crtc.fb_id = framebuffer;
        crtc.set_connectors_ptr = pointerValue(&connector);
        crtc.count_connectors = 1;
        crtc.mode_valid = 1;
        std::memcpy(&crtc.mode, m_mode.data(), sizeof(crtc.mode));
        if (drmIoctl(m_fd, DRM_IOCTL_MODE_SETCRTC, &crtc) != 0) {
            qWarning("kms: cannot set the mode on %s: %s", qPrintable(m_outputName), std::strerror(errno));
            return false;
        }
        m_modeSet = true;
        return true;
    }
    waitForFlip();
    drm_mode_crtc_page_flip flip{};
    flip.crtc_id = m_crtc;
    flip.fb_id = framebuffer;
    flip.flags = DRM_MODE_PAGE_FLIP_EVENT;
    if (drmIoctl(m_fd, DRM_IOCTL_MODE_PAGE_FLIP, &flip) != 0) {
        // No flips (some simple drivers): set the framebuffer straight away.
        drm_mode_crtc crtc{};
        std::uint32_t connector = m_connector;
        crtc.crtc_id = m_crtc;
        crtc.fb_id = framebuffer;
        crtc.set_connectors_ptr = pointerValue(&connector);
        crtc.count_connectors = 1;
        crtc.mode_valid = 1;
        std::memcpy(&crtc.mode, m_mode.data(), sizeof(crtc.mode));
        return drmIoctl(m_fd, DRM_IOCTL_MODE_SETCRTC, &crtc) == 0;
    }
    m_flipPending = true;
    waitForFlip();
    return true;
}

DumbPresenter::~DumbPresenter() {
    for (Device::Buffer &buffer : m_buffers)
        m_device->destroyBuffer(&buffer);
}

bool DumbPresenter::create() {
    for (Device::Buffer &buffer : m_buffers)
        if (!m_device->createBuffer(&buffer))
            return false;
    const QRect all(QPoint(0, 0), m_device->size());
    m_stale[0] = all;
    m_stale[1] = all;
    return true;
}

void DumbPresenter::invalidate() {
    const QRect all(QPoint(0, 0), m_device->size());
    m_stale[0] = all;
    m_stale[1] = all;
}

void DumbPresenter::present(const QImage &frame, const QRegion &region) {
    m_stale[0] += region;
    m_stale[1] += region;
    Device::Buffer &back = m_buffers[m_back];
    const QRect bounds = frame.rect().intersected(QRect(0, 0, back.width, back.height));
    for (const QRect &rect : m_stale[m_back].rects()) {
        const QRect r = rect.intersected(bounds);
        if (r.isEmpty())
            continue;
        // The frame's ARGB32 is the display's XRGB8888 in memory.
        for (int y = r.top(); y <= r.bottom(); ++y)
            std::memcpy(back.pixels + static_cast<std::size_t>(y) * back.pitch + static_cast<std::size_t>(r.left()) * 4,
                        frame.constScanLine(y) + static_cast<std::size_t>(r.left()) * 4,
                        static_cast<std::size_t>(r.width()) * 4);
    }
    m_stale[m_back] = QRegion();
    if (m_device->show(back.framebuffer))
        m_back = 1 - m_back;
}

} // namespace QtKmsPrivate
