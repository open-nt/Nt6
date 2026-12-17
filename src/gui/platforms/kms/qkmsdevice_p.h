// MIT License - see LICENSE
#pragma once

// A display output driven through the kernel's mode setting (DRM/KMS) with its own ioctls, without libdrm: the
// eglfs platform, and linuxfb with QT_QPA_FB_DRM=1, show their frames on it.
//
// The device is the first /dev/dri/cardN with a connected output, or the one that the file named by
// QT_QPA_EGLFS_KMS_CONFIG gives, as in Qt:
//
//     { "device": "/dev/dri/card1",
//       "outputs": [ { "name": "HDMI1", "mode": "1280x720" }, { "name": "VGA1", "mode": "off" } ] }
//
// An output's mode is "preferred" (the default), "current", "off" or "skip" (not used), or WIDTHxHEIGHT with an
// optional @RATE. QT_QPA_EGLFS_KMS_CONNECTOR_INDEX picks the output by its place among the device's connectors.
// Nt shows one screen: the first output that is connected and not turned off.

#include <QtCore/qsize.h>
#include <QtCore/qstring.h>
#include <QtGui/qimage.h>
#include <QtGui/qregion.h>

#include <cstdint>
#include <memory>
#include <vector>

namespace QtKmsPrivate {

// What the configuration asks of one output.
struct OutputConfig {
    QString name;
    enum Mode { Preferred, Current, Off, Size } mode = Preferred;
    QSize size;          // for Size
    int refresh = 0;     // for Size, in hertz; 0 for any
    QSizeF physicalSize; // physicalWidth and physicalHeight in millimetres, if given
};

struct Config {
    QString device;
    std::vector<OutputConfig> outputs;
};

// Reads the JSON of QT_QPA_EGLFS_KMS_CONFIG; an empty Config for text that is not valid.
Config parseConfig(const QByteArray &json);
// Reads a mode such as "1280x720", "1920x1080@60", "off" or "preferred".
OutputConfig parseMode(const QString &mode);
// The name that Qt gives a connector: its kind and its number among those of the kind, such as "HDMI1".
QString connectorName(std::uint32_t type, std::uint32_t typeId);

class Device {
public:
    // A buffer in memory that the display can show (a dumb buffer), mapped for the CPU.
    struct Buffer {
        std::uint32_t handle = 0;
        std::uint32_t framebuffer = 0; // 0 until it is registered for scan-out
        std::uint32_t pitch = 0;
        std::uint64_t size = 0;
        unsigned char *pixels = nullptr;
        int width = 0;
        int height = 0;
    };

    // Opens the device and picks the output; returns null and sets `error` if there is none.
    static std::unique_ptr<Device> open(QString *error);
    ~Device();
    Device(const Device &) = delete;
    Device &operator=(const Device &) = delete;

    int fd() const { return m_fd; }
    QString path() const { return m_path; }
    QString outputName() const { return m_outputName; }
    QSize size() const;
    QSizeF physicalSize() const { return m_physical; }
    int refreshRate() const { return m_refresh; }

    // A buffer of XRGB8888 pixels the size of the mode, registered for scan-out.
    bool createBuffer(Buffer *buffer);
    void destroyBuffer(Buffer *buffer);
    // Registers a buffer object of the GPU (a GBM buffer's handle) for scan-out; returns 0 if the device refuses it.
    std::uint32_t addFramebuffer(std::uint32_t handle, int width, int height, std::uint32_t pitch,
                                 std::uint32_t fourcc);
    void removeFramebuffer(std::uint32_t framebuffer);
    // Shows the framebuffer: sets the mode the first time, then flips to it at the next vertical blank and waits for
    // the flip, so that a frame is never drawn into a buffer on the screen.
    bool show(std::uint32_t framebuffer);
    // Shows `image` (ARGB32 premultiplied, at most 64 by 64) as the cursor of the display's cursor plane, with its
    // hot spot at the top left; returns false if the display has no cursor plane.
    bool setCursor(const QImage &image);
    void moveCursor(int x, int y);
    void hideCursor();

private:
    Device() = default;
    bool pickOutput(const Config &config, QString *error);
    void waitForFlip();

    int m_fd = -1;
    QString m_path;
    QString m_outputName;
    std::uint32_t m_connector = 0;
    std::uint32_t m_crtc = 0;
    std::vector<unsigned char> m_mode;  // the drm_mode_modeinfo to set
    std::vector<unsigned char> m_saved; // the drm_mode_crtc that was there before, put back at the end
    QSizeF m_physical;
    int m_refresh = 60;
    bool m_modeSet = false;
    bool m_flipPending = false;
    Buffer m_cursor; // 64 by 64, ARGB8888
};

// Shows frames composed in memory on a device: two buffers, one on the screen while the other is drawn, swapped at
// the vertical blank. Each frame copies only what changed, into the buffer that it draws.
class DumbPresenter {
public:
    explicit DumbPresenter(Device *device) : m_device(device) {}
    ~DumbPresenter();
    DumbPresenter(const DumbPresenter &) = delete;
    DumbPresenter &operator=(const DumbPresenter &) = delete;

    bool create();
    // Copies `region` of `frame` (ARGB32 premultiplied, the size of the mode) and shows it.
    void present(const QImage &frame, const QRegion &region);
    // Something else showed its own buffers: both have to be drawn whole again.
    void invalidate();

private:
    Device *m_device;
    Device::Buffer m_buffers[2];
    QRegion m_stale[2]; // what each buffer lacks of the frames shown since it was last drawn
    int m_back = 0;
};

} // namespace QtKmsPrivate
