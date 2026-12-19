// MIT License - see LICENSE
#pragma once

// The engine of Nt Quick Ultralite: it runs the timers and animations, finds what changed on the screen, and paints
// it with the platform's drawing engine.

#include <platform/platform.h>
#include <qul/private/items.h>

#include <cstdint>

namespace Qul {
namespace Private {

class Engine {
public:
    static Engine &instance();

    // Uses the platform's screen; Application calls it.
    void initialize(int screenIndex);
    bool isInitialized() const { return m_platform != nullptr; }

    void setRootItem(Items::Item *root);
    Items::Item *rootItem() const { return m_root; }
    const PlatformInterface::Screen *screen() const { return m_screen; }

    // Asks for a frame at the next update.
    void requestFrame();
    bool isFramePending() const { return m_framePending; }

    // One update at timestamp: events, timers and animations, then a frame if something changed. Returns the time
    // at which it wants the next update, UINT64_MAX for none.
    uint64_t update(uint64_t timestamp);

    // Paints what changed, now.
    void renderFrame();

    // A touch, at a point of the screen.
    void handleTouch(int state, float x, float y);
    void cancelTouch();
    // The item that took the current touch, if any.
    Items::Item *touchGrabber() const { return m_grabber; }
    // Forgets an item that is being destroyed.
    void itemDestroyed(Items::Item *item);

    // The number of frames painted, and the region painted last; for tests and profiling.
    uint64_t frameCount() const { return m_frames; }
    PlatformInterface::Rect lastPaintedRect() const { return m_lastPainted; }

private:
    Engine() = default;

    void collectDirty(Items::Item *item, const PlatformInterface::Transform &parentTransform, qreal parentOpacity,
                      bool parentVisible);
    void forgetRects(Items::Item *item);
    void paintItem(Items::Item *item, Items::PaintContext &context, const PlatformInterface::Transform &parent,
                   qreal parentOpacity, const PlatformInterface::Point &origin);
    void paintRect(const PlatformInterface::Rect &rect);
    Items::Item *hitTest(Items::Item *item, const PlatformInterface::Transform &parentTransform, float x, float y);

    Platform::PlatformContext *m_platform = nullptr;
    const PlatformInterface::Screen *m_screen = nullptr;
    Items::Item *m_root = nullptr;
    Items::Item *m_grabber = nullptr;
    PlatformInterface::Rect m_dirty;
    PlatformInterface::Rect m_previousDirty;
    PlatformInterface::Rect m_lastPainted;
    bool m_framePending = false;
    bool m_inUpdate = false;
    uint64_t m_frames = 0;
};

} // namespace Private
} // namespace Qul
