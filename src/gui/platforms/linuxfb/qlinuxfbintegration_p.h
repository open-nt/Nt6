// MIT License - see LICENSE
#pragma once

// The linuxfb platform: draws into the Linux framebuffer device (/dev/fb0), or with QT_QPA_FB_DRM=1 into a display
// driven through DRM/KMS, as Qt's linuxfb does. Its options, after "linuxfb:", separated by colons, are Qt's:
//
// - fb=/dev/fbN: the framebuffer device; /dev/fb0 if not given.
// - size=WIDTHxHEIGHT: the size of the screen, when the device reports another one.
// - mmsize=WIDTHxHEIGHT: the physical size of the screen in millimetres.
// - offset=XxY: where the screen starts in the framebuffer.
// - nographicsmodeswitch: leaves the console in text mode.
// - tty=/dev/ttyN: the console to switch to graphics mode; the active one if not given.
//
// Nt also takes fb= naming a plain file, with size= and depth=16, 24 or 32 (32 if not given): the frames are written
// to the file in that format, for tests and for devices that show a file mapped from memory.

#include "platforms/fb/qfbintegration_p.h"

#include <memory>

class QFbTty;

namespace QtKmsPrivate {
class Device;
class DumbPresenter;
} // namespace QtKmsPrivate

// Where the color channels are in a pixel of the framebuffer, as fb_var_screeninfo describes them.
struct QFbPixelLayout {
    struct Field {
        int offset = 0;
        int length = 0;
    };
    int bitsPerPixel = 32;
    Field red{16, 8};
    Field green{8, 8};
    Field blue{0, 8};
    Field alpha{0, 0};
};

// Writes `rect` of `frame` (ARGB32, premultiplied over black) to `pixels`, which starts at the screen's top left and
// has `stride` bytes a line, in the format of `layout`.
void qFbConvert(const QImage &frame, const QRect &rect, unsigned char *pixels, int stride,
                const QFbPixelLayout &layout);

class QLinuxFbIntegration : public QFbIntegration {
public:
    // Opens the framebuffer that `options` describes; returns null and prints why if it cannot.
    static QLinuxFbIntegration *create(const QString &options);
    ~QLinuxFbIntegration() override;

protected:
    void present(const QImage &frame, const QRegion &region) override;
    const char *platformKey() const override { return "linuxfb"; }

private:
    QLinuxFbIntegration() = default;
    bool openFramebuffer(const QString &options, QString *error);
    bool openDrm(const QString &options, QString *error);

    int m_fd = -1;
    unsigned char *m_map = nullptr;
    std::size_t m_mapSize = 0;
    unsigned char *m_screenPixels = nullptr; // the screen's top left in the mapping
    int m_stride = 0;
    QFbPixelLayout m_layout;
    std::unique_ptr<QFbTty> m_tty;
    std::unique_ptr<QtKmsPrivate::Device> m_kms;
    std::unique_ptr<QtKmsPrivate::DumbPresenter> m_kmsPresenter;
};
