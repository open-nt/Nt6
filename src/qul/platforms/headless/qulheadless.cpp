// MIT License - see LICENSE
#include <platform/headless.h>
#include <platform/platform.h>
#include <platform/singlepointtoucheventdispatcher.h>
#include <platforminterface/drawingengine.h>

#include <cstdio>
#include <cstdlib>
#include <vector>

namespace Qul {
namespace Platform {

namespace {

class HeadlessPlatform : public PlatformContext {
public:
    void initializePlatform() override {}
    uint64_t currentTimestamp() override { return m_time; }
    void scheduleEngineUpdate(uint64_t timeout) override {
        const uint64_t at = m_time + timeout;
        if (at < m_next)
            m_next = at;
    }
    uint64_t update() override {
        if (m_next <= m_time) {
            m_next = UINT64_MAX;
            PlatformInterface::updateEngine(m_time);
        }
        return m_next;
    }
    void exec() override {
        // There is no display to wait for: run until nothing is pending.
        while (update() != UINT64_MAX) {
            if (m_next > m_time)
                m_time = m_next;
        }
    }
    double rand() override { return double(std::rand()) / double(RAND_MAX); }

    PlatformInterface::Screen *availableScreens(size_t *screenCount) const override {
        *screenCount = 1;
        return const_cast<PlatformInterface::Screen *>(&m_screen);
    }
    void initializeDisplay(const PlatformInterface::Screen *screen) override {
        const int bpp = bitsPerPixel(screen->outputColorFormat());
        m_bytesPerLine = (screen->size().width() * bpp + 7) / 8;
        m_pixels.assign(std::size_t(m_bytesPerLine) * std::size_t(screen->size().height()), 0);
        m_device = new PlatformInterface::DrawingDevice(screen->outputColorFormat(), screen->size(), m_pixels.data(),
                                                        m_bytesPerLine, &m_engine);
    }
    FrameBufferingType frameBufferingType(const PlatformInterface::LayerEngine::ItemLayer *) const override {
        return m_partialPixels > 0 ? PartialBuffering : SingleBuffering;
    }
    size_t partialBufferPixelCount(const PlatformInterface::LayerEngine::ItemLayer *) const override {
        return size_t(m_partialPixels);
    }
    PlatformInterface::DrawingDevice *beginFrame(const PlatformInterface::LayerEngine::ItemLayer *,
                                                 const PlatformInterface::Rect &rect, int) override {
        if (m_partialPixels <= 0)
            return m_device;
        // A partial buffer of its own, copied to the screen in endFrame(), as a display with a small buffer does.
        const int bpp = bitsPerPixel(m_screen.outputColorFormat()) / 8;
        m_partialRect = rect;
        m_partial.assign(std::size_t(rect.width()) * std::size_t(rect.height()) * std::size_t(bpp), 0);
        delete m_partialDevice;
        m_partialDevice = new PlatformInterface::DrawingDevice(m_screen.outputColorFormat(), rect.size(),
                                                               m_partial.data(), rect.width() * bpp, &m_engine);
        m_partialDevice->setOrigin(rect.topLeft());
        return m_partialDevice;
    }
    void endFrame(const PlatformInterface::LayerEngine::ItemLayer *) override {
        if (m_partialPixels <= 0 || !m_partialDevice)
            return;
        const int bpp = bitsPerPixel(m_screen.outputColorFormat()) / 8;
        for (int y = 0; y < m_partialRect.height(); ++y) {
            for (int b = 0; b < m_partialRect.width() * bpp; ++b)
                m_pixels[std::size_t(m_partialRect.y() + y) * std::size_t(m_bytesPerLine) +
                         std::size_t(m_partialRect.x() * bpp + b)] =
                    m_partial[std::size_t(y) * std::size_t(m_partialRect.width() * bpp) + std::size_t(b)];
        }
    }

    PlatformInterface::Screen m_screen{PlatformInterface::Size(480, 272), PixelFormat_RGB32};
    PlatformInterface::DrawingEngine m_engine;
    PlatformInterface::DrawingDevice *m_device = nullptr;
    PlatformInterface::DrawingDevice *m_partialDevice = nullptr;
    PlatformInterface::Rect m_partialRect;
    std::vector<uchar> m_pixels;
    std::vector<uchar> m_partial;
    int m_bytesPerLine = 0;
    int m_partialPixels = 0;
    uint64_t m_time = 0;
    uint64_t m_next = UINT64_MAX;
    SinglePointTouchEventDispatcher m_touch{&m_screen};
};

HeadlessPlatform &platform() {
    static HeadlessPlatform p;
    return p;
}

} // namespace

PlatformContext *getPlatformInstance() { return &platform(); }

namespace Headless {

void setScreen(int w, int h, PixelFormat format) {
    platform().m_screen = PlatformInterface::Screen(PlatformInterface::Size(w, h), format);
}

void setPartialBufferPixelCount(int pixels) { platform().m_partialPixels = pixels; }

uint64_t currentTime() { return platform().m_time; }

void processEvents() { platform().update(); }

void advance(uint64_t milliseconds) {
    HeadlessPlatform &p = platform();
    const uint64_t end = p.m_time + milliseconds;
    p.update();
    while (p.m_next <= end) {
        if (p.m_next > p.m_time)
            p.m_time = p.m_next;
        p.update();
    }
    p.m_time = end;
    p.update();
}

const uchar *frameBuffer() { return platform().m_pixels.data(); }

int bytesPerLine() { return platform().m_bytesPerLine; }

int width() { return platform().m_screen.size().width(); }

int height() { return platform().m_screen.size().height(); }

uint32_t pixel(int x, int y) {
    HeadlessPlatform &p = platform();
    if (!p.m_device || x < 0 || y < 0 || x >= width() || y >= height())
        return 0;
    const PixelFormat f = p.m_screen.outputColorFormat();
    const uchar *line = p.m_pixels.data() + y * p.m_bytesPerLine;
    if (f == PixelFormat_RGB16) {
        const uint32_t v = uint32_t(line[x * 2]) | (uint32_t(line[x * 2 + 1]) << 8);
        const uint32_t r = (v >> 11) & 0x1f, g = (v >> 5) & 0x3f, b = v & 0x1f;
        return 0xff000000u | (((r << 3) | (r >> 2)) << 16) | (((g << 2) | (g >> 4)) << 8) | ((b << 3) | (b >> 2));
    }
    const uchar *px = line + x * 4;
    return 0xff000000u | (uint32_t(px[2]) << 16) | (uint32_t(px[1]) << 8) | px[0];
}

bool writePpm(const char *path) {
    std::FILE *f = std::fopen(path, "wb");
    if (!f)
        return false;
    std::fprintf(f, "P6\n%d %d\n255\n", width(), height());
    for (int y = 0; y < height(); ++y) {
        for (int x = 0; x < width(); ++x) {
            const uint32_t p = pixel(x, y);
            const unsigned char rgb[3] = {uchar(p >> 16), uchar(p >> 8), uchar(p)};
            std::fwrite(rgb, 1, 3, f);
        }
    }
    return std::fclose(f) == 0;
}

void touch(int x, int y, bool pressed) {
    SinglePointTouchEvent e;
    e.x = x;
    e.y = y;
    e.pressed = pressed;
    e.timestamp = platform().m_time;
    platform().m_touch.dispatch(e);
    platform().update();
}

} // namespace Headless
} // namespace Platform
} // namespace Qul
