// MIT License - see LICENSE
#include "qwindowscontext_p.h"

#include <cmath>

QWindowsBackingStore::QWindowsBackingStore(QWindow *window) : QPlatformBackingStore(window) {}

QWindowsBackingStore::~QWindowsBackingStore() { release(); }

void QWindowsBackingStore::release() {
    m_image = QImage(); // before the memory it points into goes
    if (m_dc) {
        if (m_previous)
            ::SelectObject(m_dc, m_previous);
        ::DeleteDC(m_dc);
    }
    if (m_bitmap)
        ::DeleteObject(m_bitmap);
    m_dc = nullptr;
    m_bitmap = nullptr;
    m_previous = nullptr;
}

void QWindowsBackingStore::resize(const QSize &size, const QRegion &staticContents) {
    (void)staticContents;
    const qreal ratio = window()->devicePixelRatio();
    const QSize native(static_cast<int>(std::lround(size.width() * ratio)),
                       static_cast<int>(std::lround(size.height() * ratio)));
    if (m_image.size() == native && m_image.devicePixelRatio() == ratio)
        return;
    release();
    if (native.isEmpty())
        return;
    BITMAPINFO info{};
    info.bmiHeader.biSize = sizeof info.bmiHeader;
    info.bmiHeader.biWidth = native.width();
    info.bmiHeader.biHeight = -native.height(); // the first row is the top one
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    info.bmiHeader.biCompression = BI_RGB;
    void *bits = nullptr;
    m_dc = ::CreateCompatibleDC(nullptr);
    m_bitmap = m_dc ? ::CreateDIBSection(m_dc, &info, DIB_RGB_COLORS, &bits, nullptr, 0) : nullptr;
    if (!m_bitmap) {
        qWarning("Nt GUI (windows): no memory for a backing store of %d x %d", native.width(), native.height());
        release();
        return;
    }
    m_previous = ::SelectObject(m_dc, m_bitmap);
    QImage image(static_cast<uchar *>(bits), native.width(), native.height(),
                 static_cast<qsizetype>(native.width()) * 4, QImage::Format_RGB32);
    image.setDevicePixelRatio(ratio);
    image.fill(Qt::white);
    m_image = image;
}

void QWindowsBackingStore::flush(QWindow *window, const QRegion &region, const QPoint &offset) {
    if (m_image.isNull() || !window || !window->handle())
        return;
    const auto target = reinterpret_cast<HWND>(window->winId());
    const HDC dc = ::GetDC(target);
    if (!dc)
        return;
    // GDI may batch its drawing; the pixels in the section are the painter's from here on.
    ::GdiFlush();
    const qreal ratio = m_image.devicePixelRatio();
    const auto toNative = [ratio](int logical) { return static_cast<int>(std::lround(logical * ratio)); };
    for (const QRect &logical : region.rects()) {
        const QRect shifted = logical.translated(offset);
        const int left = toNative(shifted.x());
        const int top = toNative(shifted.y());
        const QRect rect = QRect(left, top, toNative(shifted.x() + shifted.width()) - left,
                                 toNative(shifted.y() + shifted.height()) - top)
                               .intersected(m_image.rect());
        if (rect.isEmpty())
            continue;
        ::BitBlt(dc, rect.x() - toNative(offset.x()), rect.y() - toNative(offset.y()), rect.width(), rect.height(),
                 m_dc, rect.x(), rect.y(), SRCCOPY);
    }
    ::ReleaseDC(target, dc);
}
