// MIT License - see LICENSE
//
// The Zephyr port of Nt Quick Ultralite: the display that the devicetree chooses as zephyr,display, the touch
// controller chosen as zephyr,touch (through the input subsystem) and the kernel's clock.
#include <platform/platform.h>
#include <platform/singlepointtoucheventdispatcher.h>
#include <platforminterface/drawingengine.h>

#include <zephyr/device.h>
#include <zephyr/drivers/display.h>
#include <zephyr/kernel.h>
#include <zephyr/sys/printk.h>

#include <cstdlib>
#include <cstring>

extern "C" void nt_qul_touch_event(int x, int y, bool pressed);
extern "C" void nt_qul_input_init(void);

namespace Qul {
namespace Platform {

namespace {

// The display that the devicetree chooses, or null.
const struct device *displayDevice() {
#if DT_HAS_CHOSEN(zephyr_display)
    return DEVICE_DT_GET(DT_CHOSEN(zephyr_display));
#else
    return nullptr;
#endif
}

constexpr size_t touchQueueLength = 16;

// Allocates bytes from the C library's heap, aligned to a cache line for the display's DMA. The buffers last as long
// as the program.
uchar *allocateBuffer(size_t bytes) {
    constexpr uintptr_t align = 64;
    void *raw = std::malloc(bytes + align);
    if (!raw)
        return nullptr;
    const uintptr_t address = (reinterpret_cast<uintptr_t>(raw) + align - 1) & ~(align - 1);
    return reinterpret_cast<uchar *>(address);
}

PixelFormat toQul(enum display_pixel_format format) {
    switch (format) {
    case PIXEL_FORMAT_RGB_565:
        return PixelFormat_RGB16;
    case PIXEL_FORMAT_ARGB_8888:
    case PIXEL_FORMAT_XRGB_8888:
        return PixelFormat_RGB32;
    default:
        return PixelFormat_Invalid;
    }
}

class ZephyrPlatform : public PlatformContext {
public:
    ZephyrPlatform() { k_sem_init(&m_wakeUp, 0, 1); }

    // Called from the input thread. A touch controller reports a finger every few milliseconds, and many times while a
    // frame is drawn: a move replaces the move that still waits before it, so that the queue has room for the release.
    void postTouch(const SinglePointTouchEvent &event) {
        const k_spinlock_key_t key = k_spin_lock(&m_touchLock);
        const bool move = event.pressed && m_lastPressed;
        if (move && m_lastIsMove && m_touchCount > 0) {
            m_touches[(m_touchHead + m_touchCount - 1) % touchQueueLength] = event;
        } else if (m_touchCount < touchQueueLength) {
            m_touches[(m_touchHead + m_touchCount) % touchQueueLength] = event;
            ++m_touchCount;
        }
        m_lastPressed = event.pressed;
        m_lastIsMove = move;
        k_spin_unlock(&m_touchLock, key);
        k_sem_give(&m_wakeUp);
    }

    void initializePlatform() override {
        m_seed = k_cycle_get_32() | 1u;
        nt_qul_input_init();
        if (!displayDevice() || !device_is_ready(displayDevice())) {
            printk("Nt Quick Ultralite: the display is not ready\n");
            return;
        }
        struct display_capabilities caps = {};
        display_get_capabilities(displayDevice(), &caps);
        PixelFormat format = toQul(caps.current_pixel_format);
        if (format == PixelFormat_Invalid) {
            // Ask for a format that the engine draws, if the display offers one.
            if ((caps.supported_pixel_formats & PIXEL_FORMAT_RGB_565) != 0 &&
                display_set_pixel_format(displayDevice(), PIXEL_FORMAT_RGB_565) == 0)
                format = PixelFormat_RGB16;
            else if ((caps.supported_pixel_formats & PIXEL_FORMAT_ARGB_8888) != 0 &&
                     display_set_pixel_format(displayDevice(), PIXEL_FORMAT_ARGB_8888) == 0)
                format = PixelFormat_RGB32;
        }
        if (format == PixelFormat_Invalid) {
            printk("Nt Quick Ultralite: the display's pixel format is not RGB565 or ARGB8888\n");
            return;
        }
        m_screen = PlatformInterface::Screen(PlatformInterface::Size(caps.x_resolution, caps.y_resolution), format);
        m_hasScreen = true;
    }

    uint64_t currentTimestamp() override { return uint64_t(k_uptime_get()); }

    void scheduleEngineUpdate(uint64_t timeout) override {
        const uint64_t at = currentTimestamp() + timeout;
        if (at < m_next) {
            m_next = at;
            k_sem_give(&m_wakeUp);
        }
    }

    uint64_t update() override {
        SinglePointTouchEvent event;
        while (takeTouch(event))
            m_touch.dispatch(event);
        const uint64_t now = currentTimestamp();
        if (m_next <= now) {
            m_next = UINT64_MAX;
            PlatformInterface::updateEngine(now);
        }
        return m_next;
    }

    void exec() override {
        for (;;) {
            const uint64_t next = update();
            const uint64_t now = currentTimestamp();
            if (next == UINT64_MAX)
                k_sem_take(&m_wakeUp, K_FOREVER);
            else if (next > now)
                k_sem_take(&m_wakeUp, K_MSEC(int64_t(next - now)));
        }
    }

    double rand() override {
        // xorshift32: enough for Math.random(), and needs no entropy driver.
        m_seed ^= m_seed << 13;
        m_seed ^= m_seed >> 17;
        m_seed ^= m_seed << 5;
        return double(m_seed) / 4294967296.0;
    }

    void consoleWrite(char character) override { printk("%c", character); }

    PlatformInterface::Screen *availableScreens(size_t *screenCount) const override {
        *screenCount = m_hasScreen ? 1 : 0;
        return m_hasScreen ? const_cast<PlatformInterface::Screen *>(&m_screen) : nullptr;
    }

    void initializeDisplay(const PlatformInterface::Screen *screen) override {
        const int bpp = bitsPerPixel(screen->outputColorFormat()) / 8;
        const int w = screen->size().width();
        m_bytesPerLine = w * bpp;
#if CONFIG_NT_QUL_FRAMEBUFFERS > 0
        const int h = screen->size().height();
        // Whole frames, which the display driver shows from where they are when it can.
        const size_t bytes = size_t(m_bytesPerLine) * size_t(h);
        for (int i = 0; i < CONFIG_NT_QUL_FRAMEBUFFERS; ++i) {
            m_buffers[i] = allocateBuffer(bytes);
            if (!m_buffers[i]) {
                printk("Nt Quick Ultralite: no memory for a %dx%d framebuffer\n", w, h);
                return;
            }
            std::memset(m_buffers[i], 0, bytes);
        }
#else
        // One strip of the screen, drawn and sent to the display in turn.
        const size_t bytes = size_t(CONFIG_NT_QUL_PARTIAL_BUFFER_PIXELS) * size_t(bpp);
        m_buffers[0] = allocateBuffer(bytes);
        if (!m_buffers[0]) {
            printk("Nt Quick Ultralite: no memory for the partial framebuffer\n");
            return;
        }
#endif
        m_device = new PlatformInterface::DrawingDevice(screen->outputColorFormat(), screen->size(), m_buffers[0],
                                                        m_bytesPerLine, &m_engine);
        display_blanking_off(displayDevice());
    }

    FrameBufferingType frameBufferingType(const PlatformInterface::LayerEngine::ItemLayer *) const override {
#if CONFIG_NT_QUL_FRAMEBUFFERS == 2
        return FlippedDoubleBuffering;
#elif CONFIG_NT_QUL_FRAMEBUFFERS == 1
        return SingleBuffering;
#else
        return PartialBuffering;
#endif
    }

    size_t partialBufferPixelCount(const PlatformInterface::LayerEngine::ItemLayer *) const override {
#if CONFIG_NT_QUL_FRAMEBUFFERS > 0
        return 0;
#else
        return CONFIG_NT_QUL_PARTIAL_BUFFER_PIXELS;
#endif
    }

    PlatformInterface::DrawingDevice *beginFrame(const PlatformInterface::LayerEngine::ItemLayer *,
                                                 const PlatformInterface::Rect &rect, int) override {
        if (!m_device)
            return nullptr;
#if CONFIG_NT_QUL_FRAMEBUFFERS > 0
        ARG_UNUSED(rect);
        m_device->setBits(m_buffers[m_back]);
        return m_device;
#else
        const int bpp = bitsPerPixel(m_screen.outputColorFormat()) / 8;
        m_strip = rect;
        m_device->setSize(rect.size());
        m_device->setBytesPerLine(rect.width() * bpp);
        m_device->setOrigin(rect.topLeft());
        return m_device;
#endif
    }

    void endFrame(const PlatformInterface::LayerEngine::ItemLayer *) override {
#if CONFIG_NT_QUL_FRAMEBUFFERS == 0
        if (!m_device || m_strip.isEmpty())
            return;
        const int bpp = bitsPerPixel(m_screen.outputColorFormat()) / 8;
        struct display_buffer_descriptor desc = {};
        desc.width = uint16_t(m_strip.width());
        desc.height = uint16_t(m_strip.height());
        desc.pitch = uint16_t(m_strip.width());
        desc.buf_size = uint32_t(m_strip.width() * m_strip.height() * bpp);
        desc.frame_incomplete = true;
        display_write(displayDevice(), uint16_t(m_strip.x()), uint16_t(m_strip.y()), &desc, m_buffers[0]);
#endif
    }

    FrameStatistics presentFrame(const PlatformInterface::Screen *, const PlatformInterface::Rect &rect) override {
        FrameStatistics stats;
        if (!m_device)
            return stats;
#if CONFIG_NT_QUL_FRAMEBUFFERS > 0
        ARG_UNUSED(rect);
        // The whole frame: drivers with framebuffers of their own, such as the i.MX RT's eLCDIF, then show it from
        // where it is instead of copying it, and wait for the next refresh.
        const int h = m_screen.size().height();
        struct display_buffer_descriptor desc = {};
        desc.width = uint16_t(m_screen.size().width());
        desc.height = uint16_t(h);
        desc.pitch = desc.width;
        desc.buf_size = uint32_t(m_bytesPerLine * h);
        desc.frame_incomplete = false;
        display_write(displayDevice(), 0, 0, &desc, m_buffers[m_back]);
#if CONFIG_NT_QUL_FRAMEBUFFERS == 2
        m_back ^= 1;
#endif
#else
        ARG_UNUSED(rect);
#endif
        return stats;
    }

private:
    bool takeTouch(SinglePointTouchEvent &event) {
        const k_spinlock_key_t key = k_spin_lock(&m_touchLock);
        const bool any = m_touchCount > 0;
        if (any) {
            event = m_touches[m_touchHead];
            m_touchHead = (m_touchHead + 1) % touchQueueLength;
            --m_touchCount;
        }
        k_spin_unlock(&m_touchLock, key);
        return any;
    }

    // Touch reports, from the input thread to the thread that runs the engine.
    struct k_spinlock m_touchLock = {};
    SinglePointTouchEvent m_touches[touchQueueLength];
    size_t m_touchHead = 0;
    size_t m_touchCount = 0;
    bool m_lastPressed = false;
    bool m_lastIsMove = false;
    // Given when an update is due earlier than the main loop is waiting for, or a touch arrived.
    struct k_sem m_wakeUp;
    PlatformInterface::Screen m_screen{PlatformInterface::Size(0, 0), PixelFormat_RGB16};
    PlatformInterface::DrawingEngine m_engine;
    PlatformInterface::DrawingDevice *m_device = nullptr;
    uchar *m_buffers[2] = {nullptr, nullptr};
    PlatformInterface::Rect m_strip;
    int m_back = 0;
    int m_bytesPerLine = 0;
    bool m_hasScreen = false;
    uint32_t m_seed = 1;
    uint64_t m_next = UINT64_MAX;
    SinglePointTouchEventDispatcher m_touch{&m_screen};
};

ZephyrPlatform &platform() {
    static ZephyrPlatform p;
    return p;
}

} // namespace

PlatformContext *getPlatformInstance() { return &platform(); }

} // namespace Platform
} // namespace Qul

// Called from the input thread by qulzephyrinput.c.
extern "C" void nt_qul_touch_event(int x, int y, bool pressed) {
    Qul::Platform::SinglePointTouchEvent event;
    event.x = x;
    event.y = y;
    event.pressed = pressed;
    event.timestamp = uint64_t(k_uptime_get());
    Qul::Platform::platform().postTouch(event);
}
